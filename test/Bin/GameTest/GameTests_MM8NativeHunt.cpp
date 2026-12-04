#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <numbers>
#include <ranges>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/Actor.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UISpell.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

static void deliveryPartyBounty(EngineController &game, const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    if (capture)
        engine->config->debug.NoVideo.setValue(false); // Startup stays headless; only authored room movies are needed.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->pCharacters[0].CanAct());
    ASSERT_TRUE(pParty->pCharacters[1].CanAct());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    const auto stats = std::array{pParty->pCharacters[0]._stats, pParty->pCharacters[1]._stats};
    const auto mace = pParty->pCharacters[1].getSkillValue(SKILL_MACE);
    const auto sword = pParty->pCharacters[0].getSkillValue(SKILL_SWORD);
    const auto experience = std::array{pParty->pCharacters[0].experience, pParty->pCharacters[1].experience};
    const auto collected = pParty->uNumBountiesCollected;
    const auto award = static_cast<AwardId>(mm8::bountyRules().nativeAward);
    ASSERT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[award]);
    ASSERT_FALSE(pParty->pCharacters[1]._achievedAwardsBits[award]);
    const auto sourceMap = engine->_currentLoadedMapId;
    auto eligible = pActors | std::views::filter([](Actor &actor) {
        const int id = std::to_underlying(actor.monsterInfo.id);
        return actor.CanAct() && actor.hp == actor.monsterInfo.hp && id > mm8::bountyRules().npcExcludedLast && id <= mm8::bountyRules().npcMonsterCount &&
            actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY;
    });
    const auto neighbours = [&](const Actor &actor) {
        return std::ranges::count_if(pActors, [&](const Actor &other) {
            return other.id != actor.id && other.CanAct() && (other.pos - actor.pos).length() < 2048;
        });
    };
    // Count native bystanders too: a party-friendly actor can compete for the kill. Keep original actors unchanged.
    const auto weakest = std::ranges::min_element(eligible, {}, [&](const Actor &actor) {
        return std::pair(pMonsterStats->infos[actor.monsterInfo.id].level, neighbours(actor));
    });
    ASSERT_NE(weakest, eligible.end());
    const int actorId = weakest->id;
    const auto monster = weakest->monsterInfo.id;
    const auto originalInfo = weakest->monsterInfo;
    const auto originalPosition = weakest->pos;
    ::testing::Test::RecordProperty("nearbyActors", neighbours(*weakest));
    ::testing::Test::RecordProperty("nativeActor", actorId);
    ::testing::Test::RecordProperty("nativeTarget", std::to_underlying(monster));
    ::testing::Test::RecordProperty("nativeLevel", originalInfo.level);
    ::testing::Test::RecordProperty("nativeHP", originalInfo.hp);
    ::testing::Test::RecordProperty("nativeExperience", originalInfo.exp);
    ::testing::Test::RecordProperty("nativeTableExperience", pMonsterStats->infos[monster].exp);
    game.goToInventory(0);
    const auto equip = [&](ItemType type, ItemSlot slot) {
        auto entries = pParty->pCharacters[0].inventory.entries();
        const auto found = std::ranges::find_if(entries, [type](auto entry) {
            return entry.zone() == INVENTORY_ZONE_GRID && entry->type() == type;
        });
        ASSERT_NE(found, entries.end());
        const auto entry = *found;
        const auto id = entry->itemId;
        const auto cell = entry.geometry().topLeft();
        game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + cell * 32 + Pointi(16, 16));
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, id);
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(pParty->pCharacters[0].inventory.entry(slot));
        ASSERT_EQ(pParty->pCharacters[0].inventory.entry(slot)->itemId, id);
    };
    equip(ITEM_TYPE_SINGLE_HANDED, ITEM_SLOT_MAIN_HAND);
    equip(ITEM_TYPE_ARMOUR, ITEM_SLOT_ARMOUR);
    if (capture)
        capture("prepared");
    game.goToGame();
    bounty_test::enterProvider(game);
    auto *random = application->component<EngineRandomComponent>();
    const auto originalRandom = random->captureGameplayState();
    {
        MM_AT_SCOPE_EXIT(random->setType(originalRandom.type); random->restoreGameplayState(originalRandom));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, uint32_t(std::to_underlying(monster) - 2)});
        bounty_test::request(game); // Controlled offer only. Neither combatant's stats or HP are edited.
    }
    ASSERT_EQ(pParty->mm8BountyBoards[0].target, monster);
    game.goToGame();
    // Prepare through the recruited Cleric's actual spellbook, before placing the party at the native encounter.
    ASSERT_TRUE(pParty->pCharacters[1].knowsSpell(SPELL_SPIRIT_BLESS));
    int blessingManaSpent = 0;
    for (int slot = 0; slot < 2; ++slot) {
        for (int frame = 0; frame < 1000 && pParty->pCharacters[1].timeToRecovery > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(pParty->pCharacters[1].timeToRecovery, 0_ticks);
        const int mana = pParty->pCharacters[1].mana;
        game.castSpell(1, SPELL_SPIRIT_BLESS);
        game.tick();
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        game.pressAndReleaseKey(slot == 0 ? PlatformKey::KEY_DIGIT_1 : PlatformKey::KEY_DIGIT_2);
        game.tick(2);
        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_TRUE(pParty->pCharacters[slot].pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        EXPECT_LT(pParty->pCharacters[1].mana, mana);
        blessingManaSpent += mana - pParty->pCharacters[1].mana;
    }
    bool visible = false;
    for (const Vec3f offset : {Vec3f(-240, 0, 0), Vec3f(0, -240, 0), Vec3f(240, 0, 0), Vec3f(0, 240, 0)}) {
        const int yaw = std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi);
        game.teleportTo(sourceMap, originalPosition + offset, yaw);
        try {
            game.pointMouseAtActor(actorId);
            visible = true;
            break;
        } catch (const Exception &) {
            // An original tree or slope can occlude the first approach. Only the initial party position is a fixture.
        }
    }
    ASSERT_TRUE(visible);
    int attacks = 0;
    int aimFailures = 0;
    int lowestHP = originalInfo.hp;
    int longestDistance = 0;
    for (int attempt = 0; attempt < 120; ++attempt) {
        if (engine->_currentLoadedMapId != sourceMap || actorId >= pActors.size() || !pParty || pParty->pCharacters.empty() ||
            std::ranges::none_of(pParty->pCharacters, [](const Character &member) { return member.CanAct(); }) || !pActors[actorId].CanAct())
            break;
        lowestHP = std::min<int>(lowestHP, pActors[actorId].hp);
        longestDistance = std::max(longestDistance, int((pActors[actorId].pos - pParty->pos).length()));
        const Vec3f target = pActors[actorId].pos + Vec3f(0, 0, pActors[actorId].height / 2.0f);
        const Vec3f delta = target - pParty->pos - Vec3f(0, 0, pParty->eyeLevel);
        const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
        game.teleportTo(sourceMap, pParty->pos, yaw, pitch); // View fixture, without displacing either combatant.
        if (engine->_currentLoadedMapId != sourceMap || actorId >= pActors.size() || !pActors[actorId].CanAct())
            break;
        try {
            game.pointMouseAtActor(actorId);
        } catch (const Exception &) {
            // Ordinary attack input also uses nearest-hostile targeting when the cursor does not hit an actor.
            ++aimFailures;
            game.moveMouse({300, 400});
        }
        if (delta.xy().length() > 300) {
            game.pressKey(PlatformKey::KEY_UP);
            game.tick(4);
            game.releaseKey(PlatformKey::KEY_UP);
        }
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot) {
            if (engine->_currentLoadedMapId != sourceMap || actorId >= pActors.size() || !pActors[actorId].CanAct())
                break;
            if (pParty->pCharacters[slot].CanAct() && pParty->pCharacters[slot].timeToRecovery == 0_ticks) {
                // Pressing the already-selected portrait key opens Inventory instead of selecting again.
                if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != slot) {
                    game.pressAndReleaseKey(slot == 0 ? PlatformKey::KEY_DIGIT_1 : PlatformKey::KEY_DIGIT_2);
                    game.tick();
                }
                ASSERT_EQ(current_screen_type, SCREEN_GAME);
                ASSERT_TRUE(pParty->hasActiveCharacter());
                ASSERT_EQ(pParty->activeCharacterIndex(), slot);
                game.pressAndReleaseKey(PlatformKey::KEY_A);
                ++attacks;
                game.tick(2);
            }
        }
        game.tick(16);
    }
    for (int frame = 0; frame < 300 && engine->_currentLoadedMapId == sourceMap && actorId < pActors.size() &&
        pActors[actorId].aiState == Dying; ++frame)
        game.tick();
    ::testing::Test::RecordProperty("attacks", attacks);
    ::testing::Test::RecordProperty("aimFailures", aimFailures);
    ::testing::Test::RecordProperty("lowestTargetHP", lowestHP);
    ::testing::Test::RecordProperty("longestDistance", longestDistance);
    ::testing::Test::RecordProperty("blessingManaSpent", blessingManaSpent);
    ::testing::Test::RecordProperty("endMap", std::to_underlying(engine->_currentLoadedMapId));
    ::testing::Test::RecordProperty("endScreen", std::to_underlying(current_screen_type));
    if (pParty) {
        ::testing::Test::RecordProperty("deaths", pParty->uNumDeaths);
        if (!pParty->pCharacters.empty())
            ::testing::Test::RecordProperty("endHealth", pParty->pCharacters[0].health);
    }
    ASSERT_EQ(engine->_currentLoadedMapId, sourceMap);
    ASSERT_LT(actorId, pActors.size());
    ASSERT_NE(pParty, nullptr);
    ASSERT_FALSE(pParty->pCharacters.empty());
    ASSERT_TRUE(pParty->pCharacters[0].CanAct());
    EXPECT_EQ(pActors[actorId].monsterInfo.level, originalInfo.level);
    EXPECT_EQ(pActors[actorId].monsterInfo.hp, originalInfo.hp);
    EXPECT_EQ(pActors[actorId].monsterInfo.ac, originalInfo.ac);
    ASSERT_EQ(pParty->pCharacters.size(), 2);
    EXPECT_EQ(pParty->pCharacters[0]._stats, stats[0]);
    EXPECT_EQ(pParty->pCharacters[1]._stats, stats[1]);
    EXPECT_EQ(pParty->pCharacters[1].getSkillValue(SKILL_MACE), mace);
    EXPECT_EQ(pParty->uNumDeaths, 0);
    EXPECT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_SWORD), sword);
    ASSERT_EQ(pActors[actorId].aiState, Dead);
    ASSERT_TRUE(pParty->mm8BountyBoards[0].killed);
    EXPECT_GT(attacks, 0);
    EXPECT_LE(pActors[actorId].hp, 0);
    EXPECT_GT(pParty->pCharacters[0].experience, experience[0]);
    EXPECT_GT(pParty->pCharacters[1].experience, experience[1]);
    EXPECT_FALSE(engine->config->debug.NoDamage.value());
    EXPECT_FALSE(engine->config->debug.NoActors.value());
    if (capture) {
        // Capture-only viewpoint after the normal fight. The original corpse and living enemies stay unchanged.
        game.teleportTo(sourceMap, pActors[actorId].pos + Vec3f(-700, 0, 0), 0, -10);
        capture("victory");
    }
    const auto gold = pParty->GetGold();
    const auto reward = mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[monster].level;
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_EQ(pParty->uNumBountiesCollected, collected + reward);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[award]);
    EXPECT_TRUE(pParty->pCharacters[1]._achievedAwardsBits[award]);
    EXPECT_FALSE(pParty->pCharacters.rosterAt(1)._achievedAwardsBits[award]);
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    EXPECT_FALSE(pParty->mm8BountyBoards[0].killed);
    if (capture) {
        ASSERT_NE(pMovie_Track, nullptr);
        capture("reward");
    }
    game.goToGame();
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    EXPECT_EQ(pParty->GetGold(), gold + reward);
    EXPECT_EQ(pParty->uNumBountiesCollected, collected + reward);
}

GAME_TEST(MM8NativeHunt, DeliveryPartyBounty) {
    deliveryPartyBounty(game);
}

GAME_TEST(MM8NativeHunt, DISABLED_DeliveryPartyCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BOUNTY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    deliveryPartyBounty(game, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
