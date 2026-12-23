#include <algorithm>
#include <array>
#include <cstdlib>
#include <cmath>
#include <numbers>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "BookshelfForTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8MissileDataTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"
#include "Engine/Timer.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8Bounty.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8FortuneState.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Spells/MM8SharedSpells1.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace md = missile_data_test;

namespace {
class FortuneLaunch {
 public:
    FortuneLaunch() {
        if (const char *old = std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL"))
            _old = old;
        ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", "1", 1);
    }
    ~FortuneLaunch() {
        closeMonsterLootPopup();
        if (_old)
            ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", _old->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    }
 private:
    std::optional<std::string> _old;
};

class ChestOnlyLaunchOff {
 public:
    ChestOnlyLaunchOff() {
        if (const char *old = std::getenv("ENROTH_MM8_CHEST_REROLL"))
            _old = old;
        ::setenv("ENROTH_MM8_CHEST_REROLL", "0", 1);
    }
    ~ChestOnlyLaunchOff() {
        if (_old)
            ::setenv("ENROTH_MM8_CHEST_REROLL", _old->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_CHEST_REROLL");
    }
 private:
    std::optional<std::string> _old;
};

class FortuneLaunchFlags {
 public:
    explicit FortuneLaunchFlags(bool on) : FortuneLaunchFlags(on, on) {}
    FortuneLaunchFlags(bool chests, bool monsters) {
        for (auto [name, on] : {std::pair("ENROTH_MM8_CHEST_REROLL", chests), std::pair("ENROTH_MM8_MONSTER_LOOT_REROLL", monsters)}) {
            const char *old = std::getenv(name);
            _old.emplace_back(name, old ? std::optional<std::string>(old) : std::nullopt);
            ::setenv(name, on ? "1" : "0", 1); // Atlas always passes both, "1" or "0".
        }
    }
    ~FortuneLaunchFlags() {
        closeMonsterLootPopup();
        for (const auto &[name, old] : _old) {
            if (old)
                ::setenv(name.c_str(), old->c_str(), 1);
            else
                ::unsetenv(name.c_str());
        }
    }
 private:
    std::vector<std::pair<std::string, std::optional<std::string>>> _old;
};

bool hudSwitchShown(std::string_view id) {
    return std::ranges::find(pPrimaryWindow->vButtons, id, &GUIButton::id) != pPrimaryWindow->vButtons.end();
}

void createFortuneHero(EngineController &game, Class clazz = CLASS_MM8_KNIGHT) {
    fortune_test::createHero(game, clazz);
}

GUIWindow_MonsterLoot *popup() {
    for (GUIWindow *window : lWindowList)
        if (auto *result = dynamic_cast<GUIWindow_MonsterLoot *>(window))
            return result;
    return nullptr;
}

void captureNativeFortunePopup(EngineController &game, const char *variable) {
    const char *path = std::getenv(variable);
    if (!path)
        return;
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_NE(popup(), nullptr);
    const auto frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    ASSERT_EQ(popup()->vButtons.size(), 3u);
    for (const GUIButton *button : popup()->vButtons) {
        ASSERT_TRUE(Recti(469, 23, 171, 344).contains(button->rect)) << button->id;
        EXPECT_LE(button->rect.y + button->rect.h, mm8HudBaseBar.position.y);
        ASSERT_EQ(button->vTextures.size(), 1u);
        const RgbaImage &background = button->vTextures[0]->rgba();
        EXPECT_EQ(background.size(), button->rect.size());
        EXPECT_TRUE(std::ranges::all_of(background.pixels(), [](Color pixel) { return pixel.a == 255; }));
        for (const GUIButton *other : popup()->vButtons)
            if (button != other)
                EXPECT_FALSE(button->rect.intersects(other->rect));
    }
    writeOffscreenCapture(path, frame);
}

int makeCorpse(EngineController &game) {
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + forward * 400, static_cast<MonsterId>(4), SPAWN_DUMMY);
    actor->hp = 1;
    // Declared random-only corpse source. Authored carried or materialized items remain ineligible in production.
    actor->attributes &= ~ACTOR_HAS_ITEM;
    actor->carriedItemId = ITEM_NULL;
    for (Item &item : actor->items)
        item.Reset();
    actor->monsterInfo.goldDiceRolls = 2;
    actor->monsterInfo.goldDiceSides = 6;
    actor->monsterInfo.treasureDropChance = 100;
    actor->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_6;
    actor->monsterInfo.treasureType = RANDOM_ITEM_ANY;
    return actor->id;
}

void killCorpse(EngineController &game, int actor) {
    for (int frame = 0; frame < 300 && !pActors[actor].IsNotAlive(); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actor].aiState != Dead; ++frame)
        game.tick();
    ASSERT_EQ(pActors[actor].aiState, Dead);
}

void clickCorpseInRange(EngineController &game, int actor) {
    // Actual attack knockback can move the corpse beyond the 512-unit interaction range. pointMouseAtActor
    // checks the much larger ranged-attack range, so a successful hover alone does not prove loot can be clicked.
    game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(300, 0, 0), 0);
    game.pointMouseAtActor(actor);
    const auto picked = engine->PickMouseForTargeting();
    ASSERT_EQ(picked.pid, Pid::actor(actor));
    ASSERT_LT(picked.depth, engine->config->gameplay.MouseInteractionDepth.value());
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
}

void killAndClick(EngineController &game, int actor) {
    ASSERT_NO_FATAL_FAILURE(killCorpse(game, actor));
    ASSERT_TRUE(pActors[actor].canRerollLoot());
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
}

void clickEvent(EngineController &game, int event) {
    // Explicit interpreter transaction fixture: source identity is declared; popup controls are ordinary input.
    game.runGameRoutine([&] {
        beginClickedLootCapture();
        runEvent(EvtContext(EVT_SOURCE_MAP, event, Pid::face(0)));
        finishClickedLootCapture();
    });
    game.tick();
}

std::vector<MM8ItemRecord> chestLoot(int chest) {
    std::vector<MM8ItemRecord> result;
    for (auto entry : vChests[chest].inventory.entries())
        result.push_back(captureMM8WorldItem(*entry, mm8::liveInventoryContext()));
    return result;
}

std::optional<std::pair<int, ItemId>> shownCorpseOffer() {
    if (const GUIWindow_MonsterLoot *window = popup())
        return std::pair(window->offer().gold, window->offer().item.itemId);
    return std::nullopt;
}

void installRandomEvent(int event, ItemId fixed = ITEM_NULL) {
    EvtInstruction gate;
    gate.opcode = EVENT_Compare;
    gate.data.variable_descr = {static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + 1), 1};
    gate.target_step = 4;
    engine->_localEventMap.add(event, gate);
    EvtInstruction effect;
    effect.step = 1;
    effect.opcode = EVENT_Add;
    effect.data.variable_descr = {VAR_MapPersistentVariable_0, 1};
    engine->_localEventMap.add(event, effect);
    EvtInstruction reward;
    reward.step = 2;
    reward.opcode = EVENT_GiveItem;
    reward.data.give_item_descr = {ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, fixed};
    engine->_localEventMap.add(event, reward);
    effect.step = 3;
    effect.data.variable_descr.type = static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + 1);
    engine->_localEventMap.add(event, effect);
    EvtInstruction exit;
    exit.step = 4;
    exit.opcode = EVENT_Exit;
    engine->_localEventMap.add(event, exit);
}

void enchantCell(EngineController &game, Pointi cell) {
    // Casts Enchant Item on the caster's item at the inventory cell and waits for the spell screen to close.
    game.castSpell(0, SPELL_WATER_ENCHANT_ITEM);
    game.tick(); // Spellbook confirmation queues the targeting request for its next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + cell * 32 + Pointi(16, 16));
    for (int frame = 0; frame < 100 && current_screen_type == SCREEN_CASTING; ++frame)
        game.tick();
}

std::optional<int> heapEvent() {
    // The global event the Ravenshore trash heap runs on its next click, while Ravenshore is loaded.
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm") || uCurrentlyLoadedLevelType != LEVEL_OUTDOOR ||
        pLevelDecorations.size() <= md::trashIndex)
        return std::nullopt;
    return md::trashEvent();
}

std::vector<std::string> receiptKeys() {
    std::vector<std::string> result;
    for (const auto &[key, receipt] : pParty->mm8Fortune.offers)
        result.push_back(key);
    return result;
}

int consumedReceipts() {
    return static_cast<int>(std::ranges::count(pParty->mm8Fortune.offers | std::views::values, true, &mm8::FortuneOffer::consumed));
}

int murmurwoodsTree(EngineController &game) {
    // Stands where the Temple of the Sun's exit arrives in Murmurwoods and returns the tree that trades a Topaz.
    game.teleportTo(pMapTable->GetMapInfo("out07.odm"), Vec3f(-9754, -10226, 1890), 0);
    const auto found = std::ranges::find(pLevelDecorations, 455, &LevelDecoration::uEventID);
    if (found == pLevelDecorations.end())
        throw Exception("Murmurwoods has no Topaz tree");
    return found - pLevelDecorations.begin();
}

int makeArtifactCorpse(EngineController &game) {
    // A tier-six corpse whose only random artifact candidate is 531, with no gold dice to draw.
    const int actor = makeCorpse(game);
    pActors[actor].monsterInfo.ac = 0;
    pActors[actor].monsterInfo.goldDiceRolls = 0;
    pParty->mm8GeneratedArtifacts.fill(true); // Declared fixture: only the random candidate and an unvisited map's artifact are unset.
    pParty->mm8GeneratedArtifacts[510 - 500] = false;
    pParty->mm8GeneratedArtifacts[531 - 500] = false;
    return actor;
}

int retainedCorpse() {
    const auto found = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.aiState == Dead && actor.monsterInfo.id == static_cast<MonsterId>(4);
    });
    return found == pActors.end() ? -1 : found->id;
}

void refillIsland(EngineController &game) {
    // The party leaves through the Abandoned Temple and comes back to a refilled island.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ScopedRollback refill(&pMapTable->pInfos[island].respawnIntervalDays, 0u);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
}

void rerollRetainedCorpseToArtifact(EngineController &game) {
    // The party opens the retained corpse, rerolls on the controlled draws that pick the available artifact, and takes it.
    const int actor = retainedCorpse();
    ASSERT_GE(actor, 0);
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
    ASSERT_TRUE(monsterLootPopupOpen());
    auto *random = application->component<EngineRandomComponent>();
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState(artifact_test::artifactInput());
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
}

} // namespace

GAME_TEST(MM8FortunesTurn, HudSwitchesAreIndependentAndNeverChangeTheLaunchCapability) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    game.tick();
    EXPECT_TRUE(fortunesTurnSwitchedOn());
    EXPECT_TRUE(otherLootRerollSwitchedOn());
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    EXPECT_FALSE(fortunesTurnSwitchedOn());
    EXPECT_TRUE(otherLootRerollSwitchedOn());
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    EXPECT_FALSE(otherLootRerollSwitchedOn());
    EXPECT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    EXPECT_TRUE(fortunesTurnSwitchedOn());
    EXPECT_FALSE(otherLootRerollSwitchedOn());
}

GAME_TEST(MM8FortunesTurn, CorpseInputRetainsPreviewRefusesOccupiedCursorAndPaysOnlyTheAcceptedResultOnce) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    const auto gold = pParty->uNumGold;
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    ASSERT_NE(popup(), nullptr);
    const std::string key = popup()->mm8ReceiptKey();
    ASSERT_FALSE(key.empty());
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(popup()->offer().item.IsIdentified());
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, artifacts);
    const auto accepted = pParty->mm8Fortune.offers.at(key);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8Fortune.offers.at(key), accepted);
    EXPECT_EQ(pParty->uNumGold, gold);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(true);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(key), accepted);
    game.runGameRoutine([] {
        Item held;
        mm8::setItemIdIntoNull(&held, static_cast<ItemId>(180)); // MM8 Amber, one native inventory cell.
        pParty->setHoldingItem(held);
        for (Character &hero : pParty->pCharacters)
            for (int i = 0; i < 140 && mm8::addItemById(&hero.inventory, static_cast<ItemId>(180)); ++i) {}
    });
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_FALSE(pParty->mm8Fortune.offers.at(key).consumed);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(180));
    game.runGameRoutine([] { pParty->pPickedItem.Reset(); });
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(key)); // Native Removed state safely retires this consumed corpse receipt.
    EXPECT_EQ(mm8::currencyBits(pParty->uNumGold), mm8::currencyBits(gold) + accepted.gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(accepted.currentOffer.rawDword(MM8ItemDword::NUMBER)));
    EXPECT_EQ(pActors[actor].aiState, Removed);
    const auto after = pParty->uNumGold;
    game.runGameRoutine([&] { pActors[actor].LootActor(); }); // A stale queued source call cannot loot the removed owner again.
    EXPECT_EQ(pParty->uNumGold, after);
}

GAME_TEST(MM8FortunesTurn, NativeFixedAndMaterializedCorpseLootCannotBecomeRandomOffers) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    ASSERT_NO_FATAL_FAILURE(killCorpse(game, actor));
    ASSERT_TRUE(pActors[actor].canRerollLoot());
    pActors[actor].attributes |= ACTOR_HAS_ITEM;
    EXPECT_FALSE(pActors[actor].canRerollLoot());
    pActors[actor].attributes &= ~ACTOR_HAS_ITEM;
    for (Item &item : pActors[actor].items) {
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(180));
        EXPECT_FALSE(pActors[actor].canRerollLoot());
        item.Reset();
    }
    pActors[actor].carriedItemId = static_cast<ItemId>(180);
    EXPECT_FALSE(pActors[actor].canRerollLoot());
    const auto before = std::ranges::distance(pParty->pCharacters[0].inventory.entries());
    const auto gold = pParty->uNumGold;
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_TRUE(pParty->mm8Fortune.offers.empty());
    EXPECT_EQ(pActors[actor].aiState, Removed);
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries()), before + 1);
    EXPECT_TRUE(std::ranges::any_of(pParty->pCharacters[0].inventory.entries(),
        [](const auto entry) { return entry->itemId == static_cast<ItemId>(180); }));
    EXPECT_GT(pParty->uNumGold, gold);
}

GAME_TEST(MM8FortunesTurn, ClickedRandomEffectsExecuteOnceThroughRerollCancelCodecRoundTripAndToggle) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    installRandomEvent(900);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_NE(popup(), nullptr);
    const std::string key = popup()->mm8ReceiptKey();
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
    EXPECT_EQ(engine->_persistentVariables.mapVars[1], 1);
    for (int i = 0; i < 4; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    const auto pending = pParty->mm8Fortune;
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    const Blob encoded = mm8::encodeFortuneState(pending);
    pParty->mm8Fortune = {};
    mm8::decodeFortuneState(encoded, &pParty->mm8Fortune);
    EXPECT_EQ(pParty->mm8Fortune, pending);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8Fortune, pending);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_TRUE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->mm8Fortune, pending);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 1);
    EXPECT_EQ(engine->_persistentVariables.mapVars[1], 1);
    pParty->pPickedItem.Reset();
    engine->_persistentVariables.mapVars[1] = 0; // Explicit reset for the separate fixed-reward control.
    installRandomEvent(901, static_cast<ItemId>(180));
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 901));
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(180)); // Fixed rewards retain the native route.
}

GAME_TEST(MM8FortunesTurn, NativeD09BookshelfUsesEveryAuthoredEdgeWithoutRepeatingItsExhaustion) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    ASSERT_EQ(engine->_persistentVariables.mapVars[52], 0);
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Native outer branch, first book, exhaustion tail.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_TRUE(random.consumed());
    }
    ASSERT_NE(popup(), nullptr);
    const std::string key = popup()->mm8ReceiptKey();
    const auto source = pParty->mm8Fortune.offers.at(key);
    ASSERT_EQ(source.kind, mm8::FortuneSource::Bookshelf);
    ASSERT_EQ(source.bookshelfChoices.size(), 6u);
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
    for (int edge = 0; edge < 6; ++edge) {
        bookshelf_test::ScopedBookshelfRng random({edge});
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        EXPECT_TRUE(random.consumed());
        EXPECT_EQ(popup()->offer().item.itemId, static_cast<ItemId>(source.bookshelfChoices[edge]));
        EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    game.pressAndReleaseButton(BUTTON_LEFT); // Same shelf reopens its retained sixth (empty) result.
    game.tick();
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(popup()->offer().item.itemId, ITEM_NULL);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
    engine->_persistentVariables.mapVars[52] = 0; // Declared native availability reset, without deleting old receipts.
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    {
        bookshelf_test::ScopedBookshelfRng random({3, 1, 0});
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        EXPECT_TRUE(random.consumed());
    }
    ASSERT_NE(popup(), nullptr);
    EXPECT_NE(popup()->mm8ReceiptKey(), key);
    const auto &reset = pParty->mm8Fortune.offers.at(popup()->mm8ReceiptKey());
    EXPECT_EQ(reset.transaction, 1u);
    EXPECT_TRUE(popup()->offer().item.IsIdentified()); // Native by-ID book grants are already identified.
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
    EXPECT_EQ(engine->_persistentVariables.mapVars[52], 1);
}

GAME_TEST(MM8FortunesTurn, NativeBountyPopupKeepsThePeriodAndRejectsKilledOrClaimedTargets) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    bounty_test::enterProvider(game);
    bounty_test::request(game);
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Bounty);
    const auto deadline = pParty->mm8BountyBoards[0].nextGeneration;
    const auto gold = pParty->uNumGold;
    for (int i = 0; i < 10; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        const int target = std::to_underlying(pParty->mm8BountyBoards[0].target);
        EXPECT_GE(target, 1);
        EXPECT_LE(target, mm8::bountyRules().npcMonsterCount);
        EXPECT_FALSE(target >= mm8::bountyRules().npcExcludedFirst && target <= mm8::bountyRules().npcExcludedLast);
        EXPECT_EQ(pParty->mm8BountyBoards[0].nextGeneration, deadline);
        EXPECT_EQ(pParty->uNumGold, gold);
    }
    ASSERT_NO_FATAL_FAILURE(captureNativeFortunePopup(game, "MM8_FORTUNE_BOUNTY_CAPTURE_PATH"));
    pParty->mm8BountyBoards[0].progress = 1; // Native NPC refusal, including a board previously offered by a town hall.
    const auto refused = pParty->mm8BountyBoards[0];
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, refused.target);
    EXPECT_EQ(pParty->mm8BountyBoards[0].progress, refused.progress);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    pParty->mm8BountyBoards[0].progress = 0;
    pParty->mm8BountyBoards[0].killed = true;
    const auto killed = pParty->mm8BountyBoards[0].target;
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, killed);
    EXPECT_EQ(pParty->uNumGold, gold);
    pParty->mm8BountyBoards[0].target = MONSTER_INVALID;
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(pParty->mm8BountyBoards[0].target, MONSTER_INVALID);
    EXPECT_EQ(pParty->uNumGold, gold);
}

GAME_TEST(MM8FortunesTurn, BountyKeepButtonClosesThePopupOnTheRerolledHunt) {
    // Keep on a bounty popup should close it and leave the board and the provider's reply on the rerolled hunt, without
    // paying or collecting anything.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    bounty_test::enterProvider(game);
    auto state = tapes.custom([] { return std::pair(monsterLootPopupOpen(), pParty->mm8BountyBoards[0].target); });
    auto reply = tapes.custom([] { return current_npc_text; });
    auto gold = tapes.gold();
    auto collected = tapes.custom([] { return pParty->uNumBountiesCollected; });
    test.startTaping();
    bounty_test::request(game);
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Bounty);
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Take"); // Shown as Keep on a bounty.
    game.tick();
    ASSERT_GE(state.size(), 3u);
    const auto rerolled = state[state.size() - 2];
    EXPECT_TRUE(rerolled.first);
    EXPECT_EQ(state.back(), std::pair(false, rerolled.second));
    ASSERT_NE(rerolled.second, MONSTER_INVALID);
    EXPECT_NE(reply.back().find(pMonsterStats->infos[rerolled.second].name), std::string::npos);
    EXPECT_EQ(gold.size(), 1);
    EXPECT_EQ(collected.size(), 1);
}

GAME_TEST(MM8FortunesTurn, NativeOreTradeSignaturesKeepPaymentOnceWhileEachNewPaidTradeGetsItsOwnReceipt) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    bounty_test::enterProvider(game); // Real house surface; the original exchange program is an explicit backend fixture.
    const EvtProgram native = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
    for (int event : {594, 595, 596}) {
        const auto &instructions = native.function(event);
        for (int step : {9, 13, 17, 21, 25, 29})
            EXPECT_TRUE(mm8::isNativeOreFortuneReward(EvtContext(EVT_SOURCE_GLOBAL, event), instructions, native.instruction(event, step)));
        auto changed = instructions;
        const auto cost = std::ranges::find(changed, 8, &EvtInstruction::step);
        ASSERT_NE(cost, changed.end());
        cost->data.variable_descr.value = 686; // The wrong native payment must not acquire Fortune authority.
        EXPECT_FALSE(mm8::isNativeOreFortuneReward(EvtContext(EVT_SOURCE_GLOBAL, event), changed, native.instruction(event, 9)));
    }
    game.runGameRoutine([] {
        Item ore;
        mm8::setItemIdIntoNull(&ore, static_cast<ItemId>(691));
        pParty->setHoldingItem(ore);
        runEvent(EvtContext(EVT_SOURCE_GLOBAL, 594));
    });
    game.tick();
    ASSERT_NE(popup(), nullptr);
    const std::string first = popup()->mm8ReceiptKey();
    ASSERT_EQ(pParty->mm8Fortune.offers.at(first).kind, mm8::FortuneSource::PaidService);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    const auto pending = pParty->mm8Fortune.offers.at(first);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 594)); }); // No ore remains; reopen must not charge again.
    game.tick();
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(first), pending);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(first).consumed);
    game.runGameRoutine([] {
        Item ore;
        mm8::setItemIdIntoNull(&ore, static_cast<ItemId>(691));
        pParty->setHoldingItem(ore);
        runEvent(EvtContext(EVT_SOURCE_GLOBAL, 594));
    });
    game.tick();
    ASSERT_NE(popup(), nullptr);
    const std::string second = popup()->mm8ReceiptKey();
    EXPECT_NE(second, first);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(second).transaction, 1u);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(first).consumed);
}

GAME_TEST(MM8FortunesTurn, SuccessfulNativeWeaponEnchantRerollsUseTheNativePoolAndSpendCastManaAndRecoveryOnce) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game, CLASS_MM8_NECROMANCER));
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    auto &caster = pParty->pCharacters[0];
    ASSERT_GE(caster.maxSkillMastery(SKILL_WATER), MASTERY_MASTER);
    caster.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_MASTER));
    caster.setSpellKnown(SPELL_WATER_ENCHANT_ITEM);
    caster.mana = 100;
    caster.timeToRecovery = 0_ticks;
    caster.inventory.clear();
    Item weapon;
    for (int id = 1; id <= 151; ++id) {
        Item candidate;
        mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(id));
        if (isWeapon(candidate.type()) && candidate.GetValue() >= 250) {
            weapon = candidate;
            break;
        }
    }
    ASSERT_NE(weapon.itemId, ITEM_NULL);
    const Item &enchanted = *caster.inventory.add(Pointi(0, 0), weapon);
    game.castSpell(0, SPELL_WATER_ENCHANT_ITEM);
    game.tick(); // Spellbook confirmation queues the targeting request for its next frame.
    ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    EXPECT_EQ(caster.mana, 100);
    EXPECT_EQ(caster.timeToRecovery, 0_ticks);
    game.pressAndReleaseButton(BUTTON_LEFT, {22, 48});
    for (int frame = 0; frame < 100 && !monsterLootPopupOpen(); ++frame)
        game.tick();
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Enchantment);
    ASSERT_LT(caster.mana, 100);
    const int paidMana = caster.mana;
    const auto paidRecovery = caster.timeToRecovery;
    for (int i = 0; i < 12; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
        ASSERT_NE(enchanted.specialEnchantment, ITEM_ENCHANTMENT_NULL);
        const auto &native = pItemTable->specialEnchantments[enchanted.specialEnchantment];
        EXPECT_LE(native.enchantmentLevel, 1);
        EXPECT_GT(native.chanceByItemType[enchanted.type()], 0);
        EXPECT_EQ(caster.mana, paidMana);
        EXPECT_EQ(caster.timeToRecovery, paidRecovery);
        EXPECT_EQ(enchanted.itemId, weapon.itemId);
        EXPECT_EQ(enchanted.flags & ITEM_IDENTIFIED, weapon.flags & ITEM_IDENTIFIED);
    }
    ASSERT_NO_FATAL_FAILURE(captureNativeFortunePopup(game, "MM8_FORTUNE_ENCHANT_CAPTURE_PATH"));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(caster.mana, paidMana);
    EXPECT_FALSE(monsterLootPopupOpen());
}

GAME_TEST(MM8FortunesTurn, DISABLED_CapturePendingOffersAndBothHudSwitches) {
    FortuneLaunch launch;
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    const char *stem = std::getenv("MM8_FORTUNE_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const auto checkControls = [&] {
        if (popup()) {
            for (const GUIButton *button : popup()->vButtons) {
                ASSERT_TRUE(Recti(469, 23, 171, 344).contains(button->rect)) << button->id;
                EXPECT_LT(button->rect.y + button->rect.h, mm8HudBaseBar.position.y);
                ASSERT_EQ(button->vTextures.size(), 1);
                const RgbaImage &background = button->vTextures[0]->rgba();
                EXPECT_EQ(background.size(), button->rect.size());
                EXPECT_TRUE(std::ranges::all_of(background.pixels(), [](Color pixel) { return pixel.a == 255; }));
                for (const GUIButton *other : popup()->vButtons)
                    if (button != other)
                        EXPECT_FALSE(button->rect.intersects(other->rect));
            }
        } else {
            for (int i = 0; i < 2; ++i) {
                const char *id = i == 0 ? "MonsterLoot_InGameToggle" : "OtherLoot_InGameToggle";
                const auto found = std::ranges::find(pPrimaryWindow->vButtons, std::string(id), &GUIButton::id);
                ASSERT_NE(found, pPrimaryWindow->vButtons.end());
                EXPECT_EQ((*found)->rect, mm8HudFortuneSwitchRects[i]);
            }
        }
    };
    const auto capture = [&](const char *name) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        const auto frame = drawOffscreenGameFrame(game, true);
        ASSERT_NO_FATAL_FAILURE(checkControls());
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        writeOffscreenCapture(path.c_str(), frame);
    };
    ASSERT_NO_FATAL_FAILURE(capture("hud-on"));
    const int actor = makeCorpse(game);
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Monster);
    ASSERT_NO_FATAL_FAILURE(capture("corpse-preview"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    installRandomEvent(900);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Clicked);
    ASSERT_NO_FATAL_FAILURE(capture("random-preview"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    ASSERT_FALSE(fortunesTurnSwitchedOn());
    ASSERT_FALSE(otherLootRerollSwitchedOn());
    ASSERT_NO_FATAL_FAILURE(capture("hud-off"));
}

GAME_TEST(MM8FortunesTurn, PreviewUsesTheNativeGameplayEndpointAndDoesNotPublishArtifactOrItemOwnership) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    const auto originalArtifacts = pParty->mm8GeneratedArtifacts;
    auto *random = application->component<EngineRandomComponent>();
    const auto before = random->captureGameplayState();
    MonsterLootOffer native;
    native.gold = grng->randomDice(pActors[actor].monsterInfo.goldDiceRolls, pActors[actor].monsterInfo.goldDiceSides);
    if (grng->random(100) < pActors[actor].monsterInfo.treasureDropChance)
        pItemTable->generateItem(pActors[actor].monsterInfo.treasureLevel, pActors[actor].monsterInfo.treasureType, &native.item);
    const auto expected = random->captureGameplayState();
    random->restoreGameplayState(before);
    pParty->mm8GeneratedArtifacts = originalArtifacts;
    const auto preview = mm8::rollCorpseFortune(pActors[actor]);
    EXPECT_EQ(preview.gold, native.gold);
    EXPECT_EQ(preview.item.mm8RawRecord, native.item.mm8RawRecord);
    EXPECT_EQ(random->captureGameplayState(), expected);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, originalArtifacts);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(pParty->mm8Fortune.offers.empty());
}

GAME_TEST(MM8FortunesTurn, TwoPendingPreviewsCannotClaimTheSameNativeArtifact) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    installRandomEvent(900);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_NE(popup(), nullptr);
    const std::string first = popup()->mm8ReceiptKey();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    engine->_persistentVariables.mapVars[1] = 0; // Independent declared source with its own native availability gate.
    installRandomEvent(902);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 902));
    ASSERT_NE(popup(), nullptr);
    const std::string second = popup()->mm8ReceiptKey();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    Item artifact;
    mm8::setItemIdIntoNull(&artifact, static_cast<ItemId>(500));
    artifact.postGenerate(ITEM_SOURCE_SCRIPT);
    const auto record = captureMM8ItemFields(artifact, mm8::liveItemDefinition(artifact.itemId));
    pParty->mm8Fortune.offers.at(first).currentOffer = record;
    pParty->mm8Fortune.offers.at(second).currentOffer = record; // Declared coincident native previews; no owner has collected it.
    ASSERT_FALSE(pParty->mm8GeneratedArtifacts[0]);
    openMM8FortuneReceipt(first);
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_TRUE(pParty->mm8GeneratedArtifacts[0]);
    ASSERT_TRUE(pParty->mm8Fortune.offers.at(first).consumed);
    pParty->pPickedItem.Reset();
    openMM8FortuneReceipt(second);
    game.tick();
    const auto gold = pParty->uNumGold;
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(monsterLootPopupOpen());
    EXPECT_FALSE(pParty->mm8Fortune.offers.at(second).consumed);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    ASSERT_NE(popup(), nullptr);
    EXPECT_NE(popup()->offer().item.itemId, static_cast<ItemId>(500));
}

GAME_TEST(MM8FortunesTurn, LongRepeatedTransactionsKeepNumericSerialAuthorityAndTheCurrentPendingOfferThroughForkRoundTrip) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    mm8::FortuneState state;
    const uint32_t pid = Pid::face(12).packed();
    const auto offer = [&](int generation, uint32_t serial, bool consumed) {
        mm8::FortuneOffer row;
        row.kind = mm8::FortuneSource::PaidService;
        row.mapName = "out01.odm";
        row.objectPid = pid;
        row.event = 594;
        row.instruction = 9;
        row.transaction = serial;
        row.consumed = consumed;
        const auto key = fmt::format("out01.odm:event:{}:1:{}:594:9:{}", generation, pid, serial);
        state.offers.emplace(key, row);
        return key;
    };
    const std::string pendingOld = offer(6, 2, false);
    const auto oldValue = state.offers.at(pendingOld);
    const std::string pendingCurrent = offer(7, 20000, false);
    const auto currentValue = state.offers.at(pendingCurrent);
    std::string latest;
    for (uint32_t serial = 0; serial < 12050; ++serial) {
        latest = offer(7, serial, true);
        mm8::compactFortuneOffers(&state, "out01.odm", 7, {});
        ASSERT_LE(state.offers.size(), 3u) << serial; // More transactions than the codec's row limit, without growing history.
    }
    ASSERT_EQ(state.offers.size(), 3u);
    EXPECT_EQ(state.offers.at(latest).transaction, 12049u); // Numeric ordering wins over lexicographic9999.
    ASSERT_TRUE(state.offers.contains(pendingOld)); // Its ore is already paid, so it outlives the refill.
    EXPECT_EQ(state.offers.at(pendingOld), oldValue);
    EXPECT_EQ(state.offers.at(pendingCurrent), currentValue);
    MM8ForkState fork = makeMM8NeutralForkState(makeMM8NativeForkContext());
    fork.fortune = state;
    Blob bytes;
    encodeMM8ForkState(fork, GameTitle::MM8, &bytes);
    MM8ForkState fresh;
    decodeMM8ForkState(bytes, GameTitle::MM8, &fresh);
    EXPECT_EQ(fresh.fortune, state);
    state = std::move(fresh.fortune); // Continue with the newly decoded owner, not the old source object.
    const std::string next = offer(7, 12050, true);
    mm8::compactFortuneOffers(&state, "out01.odm", 7, {});
    EXPECT_TRUE(state.offers.contains(next));
    EXPECT_FALSE(state.offers.contains(latest));
    EXPECT_EQ(state.offers.size(), 3u);
}

GAME_TEST(MM8FortunesTurn, NativeRefillAndRemovedProofRetireUnclaimableOwnersAndKeepUnknownOrClaimableRows) {
    mm8::FortuneState state;
    const auto corpse = [&](std::string map, int generation, int actor, bool consumed) {
        mm8::FortuneOffer row;
        row.kind = mm8::FortuneSource::Corpse;
        row.mapName = map;
        row.objectPid = Pid::actor(actor).packed();
        row.consumed = consumed;
        const std::string key = fmt::format("{}:corpse:{}:{}", map, generation, actor);
        state.offers.emplace(key, row);
        return key;
    };
    const auto removed = corpse("out01.odm", 10, 3, true);
    const auto stillDead = corpse("out01.odm", 10, 4, true);
    const auto old = corpse("out01.odm", 9, 5, true);
    const auto pendingOld = corpse("out01.odm", 9, 6, false);
    const auto pending = corpse("out01.odm", 10, 6, false);
    const auto pendingRemoved = corpse("out01.odm", 10, 9, false);
    const auto foreign = corpse("out02.odm", 1, 3, true);
    const auto foreignPending = corpse("out02.odm", 1, 6, false);
    const auto future = corpse("out01.odm", 11, 7, true);
    const auto event = [&](mm8::FortuneSource kind, int generation, uint32_t serial, bool consumed) {
        mm8::FortuneOffer row;
        row.kind = kind;
        row.mapName = "out01.odm";
        row.event = 594;
        row.instruction = 9;
        row.transaction = serial;
        row.consumed = consumed;
        const std::string key = fmt::format("out01.odm:event:{}:1:0:594:9:{}", generation, serial);
        state.offers.emplace(key, row);
        return key;
    };
    const auto paidPendingOld = event(mm8::FortuneSource::PaidService, 9, 0, false);
    const auto paidConsumedOld = event(mm8::FortuneSource::PaidService, 9, 1, true);
    const auto shelfPendingOld = event(mm8::FortuneSource::Bookshelf, 9, 2, false);
    const auto clickedPendingOld = event(mm8::FortuneSource::ClickedRandom, 9, 3, false);
    mm8::FortuneOffer unknown = state.offers.at(removed);
    state.offers.emplace("custom-provider:opaque", unknown);
    const std::array<uint32_t, 2> proof = {Pid::actor(3).packed(), Pid::actor(9).packed()};
    mm8::compactFortuneOffers(&state, "out01.odm", 10, proof);
    EXPECT_FALSE(state.offers.contains(removed));
    EXPECT_FALSE(state.offers.contains(old));
    EXPECT_FALSE(state.offers.contains(pendingOld));
    EXPECT_FALSE(state.offers.contains(pendingRemoved));
    EXPECT_TRUE(state.offers.contains(stillDead));
    EXPECT_TRUE(state.offers.contains(pending));
    EXPECT_TRUE(state.offers.contains(foreign));
    EXPECT_TRUE(state.offers.contains(foreignPending));
    EXPECT_TRUE(state.offers.contains(future));
    EXPECT_TRUE(state.offers.contains("custom-provider:opaque"));
    EXPECT_TRUE(state.offers.contains(paidPendingOld)); // Its ore is already paid.
    EXPECT_FALSE(state.offers.contains(paidConsumedOld));
    EXPECT_FALSE(state.offers.contains(shelfPendingOld));
    EXPECT_FALSE(state.offers.contains(clickedPendingOld));
    for (int generation = 12; generation < 112; ++generation) {
        corpse("out01.odm", generation - 1, 8, true);
        corpse("out01.odm", generation - 1, 10, false);
        mm8::compactFortuneOffers(&state, "out01.odm", generation, {});
        EXPECT_FALSE(state.offers.contains(pending));
        EXPECT_TRUE(state.offers.contains(foreign));
        EXPECT_TRUE(state.offers.contains(foreignPending));
        EXPECT_TRUE(state.offers.contains("custom-provider:opaque"));
        EXPECT_TRUE(state.offers.contains(paidPendingOld));
        EXPECT_EQ(state.offers.size(), 4u); // Proven refills accumulate neither completed nor abandoned corpses.
    }
    Blob encoded = mm8::encodeFortuneState(state);
    mm8::FortuneState fresh;
    mm8::decodeFortuneState(encoded, &fresh);
    EXPECT_EQ(fresh, state);
}

GAME_TEST(MM8FortunesTurn, RepeatedNativeGuardResetAndTakeKeepSerialAndEffectsAcrossFreshForkPublication) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    installRandomEvent(900);
    for (uint32_t serial = 0; serial < 26; ++serial) {
        if (serial == 13) {
            ASSERT_NE(engine->_mm8SessionResources->view().forkContext, nullptr);
            const auto &context = *engine->_mm8SessionResources->view().forkContext;
            const auto saved = captureMM8ForkState(*pParty, context);
            Blob bytes;
            encodeMM8ForkState(saved, GameTitle::MM8, &bytes);
            MM8ForkState loaded;
            decodeMM8ForkState(bytes, GameTitle::MM8, &loaded);
            pParty->mm8Fortune = {};
            applyMM8ForkState(loaded, context, pParty);
            EXPECT_EQ(pParty->mm8Fortune, saved.fortune);
            EXPECT_EQ(engine->_persistentVariables.mapVars[0], 13);
        }
        engine->_persistentVariables.mapVars[1] = 0; // Declared native availability reset; original prerequisites still run.
        ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
        ASSERT_NE(popup(), nullptr);
        const std::string key = popup()->mm8ReceiptKey();
        EXPECT_EQ(pParty->mm8Fortune.offers.at(key).transaction, serial);
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
        EXPECT_EQ(pParty->mm8Fortune.offers.size(), 1u);
        EXPECT_EQ(engine->_persistentVariables.mapVars[0], serial + 1);
        EXPECT_EQ(engine->_persistentVariables.mapVars[1], 1);
        pParty->pPickedItem.Reset();
    }
}

GAME_TEST(MM8FortunesTurn, MismatchedOwnPrefixReceiptCannotInterceptNativeEffectsOrBecomeTheActiveOffer) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    installRandomEvent(900);
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_NE(popup(), nullptr);
    const std::string opaqueKey = popup()->mm8ReceiptKey();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pParty->mm8Fortune.offers.at(opaqueKey).mapName = "out02.odm"; // The key and owned source no longer agree.
    const auto opaque = pParty->mm8Fortune.offers.at(opaqueKey);
    engine->_persistentVariables.mapVars[1] = 0;
    ASSERT_NO_FATAL_FAILURE(clickEvent(game, 900));
    ASSERT_NE(popup(), nullptr);
    const std::string admitted = popup()->mm8ReceiptKey();
    EXPECT_NE(admitted, opaqueKey);
    EXPECT_EQ(engine->_persistentVariables.mapVars[0], 2);
    EXPECT_EQ(engine->_persistentVariables.mapVars[1], 1);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(opaqueKey), opaque); // Preserve opaque state without granting provider authority.
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_TRUE(pParty->mm8Fortune.offers.at(admitted).consumed);
    EXPECT_EQ(pParty->mm8Fortune.offers.at(opaqueKey), opaque);
}


GAME_TEST(MM8FortunesTurn, NativeOreSmithTopicsReachAllSixProvidersAndEveryNativeTier) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    for (const auto &provider : ore_test::providers) {
        ASSERT_NO_FATAL_FAILURE(ore_test::enter(game, provider));
        const auto originalItems = ore_test::ownedItems(*pParty);
        const auto originalArtifacts = pParty->mm8GeneratedArtifacts;
        const auto gold = pParty->uNumGold;
        const auto noOreRandom = application->component<EngineRandomComponent>()->captureGameplayState();
        ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), noOreRandom);
        EXPECT_EQ(ore_test::ownedItems(*pParty), originalItems);
        for (int level = 6; level >= 1; --level) {
            SCOPED_TRACE(fmt::format("native NPC {} tier {}", provider.npc, level));
            ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 685 + level));
            ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
            ASSERT_NE(popup(), nullptr);
            const auto pending = ore_test::pendingPaid();
            EXPECT_EQ(pending.second.mapName, provider.map);
            EXPECT_EQ(pending.second.event, provider.event);
            EXPECT_EQ(pending.second.objectPid, 0u);
            EXPECT_EQ(pending.second.instruction, 9 + 4 * (6 - level));
            EXPECT_EQ(pending.second.treasureLevel, level);
            EXPECT_EQ(pending.second.itemType, provider.event - 574);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(ore_test::ownedItems(*pParty), originalItems);
            EXPECT_EQ(pParty->uNumGold, gold);
            if (provider.npc == 411 && level == 4)
                ASSERT_NO_FATAL_FAILURE(captureNativeFortunePopup(game, "MM8_FORTUNE_ORE_CAPTURE_PATH"));
            ASSERT_NO_FATAL_FAILURE(ore_test::expectTypedOffer(originalArtifacts));
            const auto accepted = pParty->mm8Fortune.offers.at(pending.first);
            game.pressGuiButton("MonsterLoot_Take");
            game.tick();
            EXPECT_FALSE(monsterLootPopupOpen());
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), accepted.currentOffer);
            EXPECT_TRUE(pParty->mm8Fortune.offers.at(pending.first).consumed);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, originalArtifacts);
            EXPECT_EQ(pParty->uNumGold, gold);
            // Independent regular matrix trials discard only their already-asserted fixture reward.
            // Durable continuation below never deletes an accepted item to manufacture space.
            game.runGameRoutine([] { (void)pParty->takeHoldingItem(); });
        }
    }
}

GAME_TEST(MM8FortunesTurn, NativeOreTopicsUseHeldPriorityAndNativeInventoryOreOrder) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::prepareStorage(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    const auto gold = pParty->uNumGold;
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyBagOre(game, 1, 691));
    const auto heldPriorityBag = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 691));
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), heldPriorityBag);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(691)), 1);
    ASSERT_NO_FATAL_FAILURE(ore_test::expectTypedOffer(artifacts));
    const auto beforeReroll = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), beforeReroll);
    ASSERT_NO_FATAL_FAILURE(ore_test::expectTypedOffer(artifacts));
    const auto first = ore_test::pendingPaid();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), first.second.currentOffer);
    game.runGameRoutine([] { (void)pParty->takeHoldingItem(); }); // Regular-matrix reward cleanup only.

    // Native comparison checks the selected bag (or held cursor), not every occupied bag.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    // No held ore: this selected native bag record pays a genuinely new transaction.
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(popup(), nullptr);
    const auto second = ore_test::pendingPaid();
    EXPECT_NE(second.first, first.first);
    EXPECT_EQ(second.second.transaction, first.second.transaction + 1);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(691)), 0);
    ASSERT_NO_FATAL_FAILURE(ore_test::expectTypedOffer(artifacts));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    game.runGameRoutine([] { (void)pParty->takeHoldingItem(); });

    // Native tier order wins over the held-item location. Higher bag ore pays, leaving lower held ore intact.
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyBagOre(game, 1, 691));
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 686));
    const auto lowerOre = ore_test::nativeItem(pParty->pPickedItem);
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(popup(), nullptr);
    const auto pending = ore_test::pendingPaid();
    EXPECT_EQ(pending.second.treasureLevel, 6);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(691)), 0);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), lowerOre);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_NE(popup(), nullptr);
    EXPECT_EQ(ore_test::pendingPaid(), pending);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), lowerOre);
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game, PlatformKey::KEY_DIGIT_2));
    const auto afterPayment = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(popup(), nullptr);
    EXPECT_EQ(ore_test::pendingPaid(), pending);
    EXPECT_EQ(ore_test::ownedItems(*pParty), afterPayment);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    ASSERT_NO_FATAL_FAILURE(ore_test::expectTypedOffer(artifacts));
    const auto accepted = ore_test::pendingPaid();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), accepted.second.currentOffer);
    EXPECT_EQ(ore_test::ownedItems(*pParty), afterPayment);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(686)), 1);
    EXPECT_EQ(pParty->uNumGold, gold);
}


GAME_TEST(MM8FortunesTurn, EnchantRerollRetainsNativeOwnerAndRefusesStaleSameIdRecord) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game, CLASS_MM8_NECROMANCER));
    ASSERT_NO_FATAL_FAILURE(ore_test::prepareStorage(game));
    const int record = fortune_test::prepareEnchantFixture(game);
    game.runGameRoutine([&] {
        Item neighbor = *pParty->pCharacters.rosterAt(0).inventory.entry(record);
        neighbor.flags |= ITEM_IDENTIFIED;
        ASSERT_TRUE(pParty->pCharacters.rosterAt(7).inventory.add(Pointi(0, 0), neighbor));
    });
    ASSERT_NO_FATAL_FAILURE(fortune_test::castEnchant(game));
    const auto neighbor = ore_test::nativeItem(*pParty->pCharacters.rosterAt(7).inventory.entry(record));
    const int mana = pParty->pCharacters.rosterAt(0).mana;
    const auto recovery = pParty->pCharacters.rosterAt(0).timeToRecovery;
    game.runGameRoutine([] {
        constexpr std::array<size_t, 2> order = {7, 0}; // Occupancy fixture, no recruitment claim.
        pack_test::setOrder(order, 1);
    });
    auto random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_NE(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ore_test::nativeItem(*pParty->pCharacters.rosterAt(7).inventory.entry(record)), neighbor);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).timeToRecovery, recovery);
    const Item accepted = *pParty->pCharacters.rosterAt(0).inventory.entry(record);
    EXPECT_EQ(ore_test::nativeItem(ore_test::popup()->offer().item), ore_test::nativeItem(accepted));

    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters.rosterAt(0).inventory;
        Item replacement = inventory.take(inventory.entry(record));
        // Native enchantment preserves identification. Change the actual prior state, whichever it was.
        if (replacement.IsIdentified())
            replacement.flags &= ~ITEM_IDENTIFIED;
        else
            replacement.flags |= ITEM_IDENTIFIED;
        ASSERT_EQ(replacement.itemId, accepted.itemId);
        ASSERT_NE(replacement.IsIdentified(), accepted.IsIdentified());
        ASSERT_NE(ore_test::nativeItem(replacement), ore_test::nativeItem(accepted));
        ASSERT_TRUE(inventory.tryRestoreAt(record, Pointi(0, 0), replacement));
    });
    auto items = ore_test::ownedItems(*pParty);
    random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana);
    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters.rosterAt(0).inventory;
        (void)inventory.take(inventory.entry(record));
        ASSERT_TRUE(inventory.tryRestoreAt(record, Pointi(0, 0), accepted));
        clearMM8SessionBacking(); // Isolate a stale session after restoring the exact expected item.
    });
    items = ore_test::ownedItems(*pParty);
    random = application->component<EngineRandomComponent>()->captureGameplayState();
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
}


GAME_TEST(MM8FortunesTurn, ChestsAndOtherLootSwitchDecidesWhetherASuccessfulEnchantOffersAReroll) {
    // With Chests & other loot switched off, a successful Enchant Item should keep its native enchantment and offer no
    // reroll. Switched back on, the next one should offer a reroll, and the switch can't be flipped while it's open.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game, CLASS_MM8_NECROMANCER));
    const int first = fortune_test::prepareEnchantFixture(game);
    int second = -1;
    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters[0].inventory;
        const Item weapon = *inventory.entry(first);
        second = inventory.add(weapon).index(); // Declared second copy of the fixture weapon.
    });
    const auto offEntry = pParty->pCharacters[0].inventory.entry(first);
    const auto onEntry = pParty->pCharacters[0].inventory.entry(second);
    const Item &offWeapon = *offEntry;
    const Item &onWeapon = *onEntry;
    auto stateTape = tapes.custom([] { return std::pair(otherLootRerollSwitchedOn(), monsterLootPopupOpen()); });
    auto offTape = tapes.custom([&offWeapon] { return offWeapon.specialEnchantment; });
    auto onTape = tapes.custom([&onWeapon] { return onWeapon.specialEnchantment; });
    test.startTaping();
    game.tick();

    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    enchantCell(game, offEntry.geometry().topLeft());
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick(); // The caster recovers from the first enchant.
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    enchantCell(game, onEntry.geometry().topLeft());
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    for (int i = 0; i < 12 && onTape.size() < 3; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();

    EXPECT_EQ(stateTape, tape(std::pair(true, false), std::pair(false, false), std::pair(true, false), std::pair(true, true),
                              std::pair(true, false)));
    ASSERT_EQ(offTape.size(), 2); // Unenchanted, then the native enchantment it keeps.
    EXPECT_EQ(offTape.front(), ITEM_ENCHANTMENT_NULL);
    ASSERT_EQ(onTape.size(), 3); // Unenchanted, enchanted, then rerolled.
    EXPECT_EQ(onTape.front(), ITEM_ENCHANTMENT_NULL);
}

GAME_TEST(MM8FortunesTurn, ClosedEnchantRerollStaysKeptAndPaidOnceWhileChestsAndOtherLootIsSwitchedOffAndOn) {
    // Enchant Item puts its result on the weapon straight away, so its reroll popup leaves nothing pending. A click on
    // Chests & other loot while the popup is open should leave the switch on, Close should keep the result, and turning
    // the switch off and on again should neither reopen the popup nor change the weapon or the caster's mana.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game, CLASS_MM8_NECROMANCER));
    const int record = fortune_test::prepareEnchantFixture(game);
    const auto entry = pParty->pCharacters[0].inventory.entry(record);
    const Item &weapon = *entry;
    auto stateTape = tapes.custom([] { return std::pair(otherLootRerollSwitchedOn(), monsterLootPopupOpen()); });
    auto enchantmentTape = tapes.custom([&weapon] { return weapon.specialEnchantment; });
    auto manaTape = charTapes.mp(0);
    auto receipts = tapes.custom([] { return receiptKeys(); });
    test.startTaping();
    game.tick();

    enchantCell(game, entry.geometry().topLeft());
    ASSERT_NE(popup(), nullptr);
    ASSERT_EQ(popup()->kind(), GUIWindow_MonsterLoot::Kind::Enchantment);
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();

    EXPECT_EQ(stateTape, tape(std::pair(true, false), std::pair(true, true), std::pair(true, false), std::pair(false, false),
                              std::pair(true, false)));
    ASSERT_EQ(enchantmentTape.size(), 2); // Unenchanted, then the result it keeps.
    EXPECT_EQ(enchantmentTape.front(), ITEM_ENCHANTMENT_NULL);
    EXPECT_EQ(manaTape, tape(100, 100 - pSpellDatas[SPELL_WATER_ENCHANT_ITEM].mana_per_skill[MASTERY_MASTER]));
    EXPECT_EQ(receipts, tape(std::vector<std::string>()));
}

GAME_TEST(MM8FortunesTurn, NativeAnyArtifactPreviewDefersReservationUntilItsFirstTake) {
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const auto actors = artifact_test::prepareCorpses(game);
    const auto ledger = pParty->mm8GeneratedArtifacts;
    const int artifact = artifact_test::expectedArtifact(ledger);
    MM8ItemRecord nativeRecord;
    game.runGameRoutine([&] {
        auto *random = application->component<EngineRandomComponent>();
        const auto original = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
        ScopedRollback restoreLedger(&pParty->mm8GeneratedArtifacts, ledger);
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState(artifact_test::artifactInput());
        EXPECT_EQ(grng->random(100), 0); // Independent native corpse-drop prefix before the ANY factory.
        Item native;
        pItemTable->generateItem(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, &native);
        EXPECT_EQ(native.itemId, static_cast<ItemId>(artifact));
        nativeRecord = captureMM8ItemFields(native, mm8::liveItemDefinition(native.itemId));
        auto expectedLedger = ledger;
        expectedLedger[artifact - 500] = true;
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, expectedLedger); // The ordinary producer reserves immediately.
        EXPECT_EQ(random->captureGameplayState(), artifact_test::artifactEndpoint());
    });
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger);
    const auto source = artifact_test::preview(game, actors[0]);
    EXPECT_EQ(source.second.currentOffer, nativeRecord);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, ledger); // The preview wrapper rolls back the native reservation.
    const auto gold = pParty->uNumGold;
    const auto items = ore_test::ownedItems(*pParty);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MONSTER_LOOT_Take, 0, 0);
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    auto expectedLedger = ledger;
    expectedLedger[artifact - 500] = true;
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, expectedLedger);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), nativeRecord);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->uNumGold, gold);
    EXPECT_EQ(pActors[actors[0]].aiState, Removed);
    EXPECT_FALSE(pParty->mm8Fortune.offers.contains(source.first));
    gameTimer->setPaused(false);
}


GAME_TEST(MM8NativeRewardConflicts, OriginalOreTopicsPublishOnceWithIndependentHeldSourcesInFreeAndFullBags) {
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    auto &hero = pParty->pCharacters[0];
    const auto context = mm8::liveInventoryContext();
    Item filler;
    for (int native = 2; native < 500; ++native) {
        Item candidate;
        mm8::setItemIdIntoNull(&candidate, static_cast<ItemId>(native), 1);
        if (candidate.type() != ITEM_TYPE_GOLD && candidate.inventorySize() == Sizei(1, 1)) {
            filler = candidate;
            break;
        }
    }
    ASSERT_NE(filler.itemId, ITEM_NULL);
    int rows = 0;
    for (int providerIndex : {0, 1, 2}) {
        ASSERT_NO_FATAL_FAILURE(ore_test::enter(game, ore_test::providers[providerIndex]));
        for (bool full : {false, true}) {
            SCOPED_TRACE(fmt::format("provider{} full{}", providerIndex, full));
            pParty->takeHoldingItem();
            hero.inventory.clear();
            ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(686), 1));
            if (full) {
                while (hero.inventory.tryAdd(filler)) {}
                ASSERT_FALSE(hero.inventory.findSpace(filler));
            }
            Item held;
            mm8::setItemIdIntoNull(&held, static_cast<ItemId>(1), 0x80000105u);
            held.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
            held.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB0 + rows);
            pParty->setHoldingItem(held); // Declared independent owner, ore prerequisite is physically in the bag.
            const auto source = captureMM8WorldItem(held, context);
            const size_t sprites = pSpriteObjects.size();
            const auto gold = pParty->GetGold();
            const auto fortune = pParty->mm8Fortune;
            ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
            ASSERT_FALSE(popup());
            ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_LT(std::to_underlying(pParty->pPickedItem.itemId), 500);
            EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(686)), 0);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_EQ(pParty->mm8Fortune, fortune);
            int preserved = 0;
            for (auto entry : hero.inventory.entries())
                preserved += ore_test::nativeItem(*entry) == source;
            int dropped = 0;
            for (size_t i = sprites; i < pSpriteObjects.size(); ++i) {
                if (pSpriteObjects[i].uObjectDescID && pSpriteObjects[i].containing_item.itemId != ITEM_NULL) {
                    EXPECT_EQ(ore_test::nativeItem(pSpriteObjects[i].containing_item), source);
                    preserved += ore_test::nativeItem(pSpriteObjects[i].containing_item) == source;
                    ++dropped;
                }
            }
            EXPECT_EQ(preserved, 1);
            EXPECT_EQ(dropped, full ? 1 : 0);
            const auto gifted = ore_test::nativeItem(pParty->pPickedItem);
            const auto inventory = ore_test::ownedItems(*pParty);
            const auto random = application->component<EngineRandomComponent>()->captureGameplayState();
            const auto worldCount = pSpriteObjects.size();
            ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), gifted);
            EXPECT_EQ(ore_test::ownedItems(*pParty), inventory);
            EXPECT_EQ(pSpriteObjects.size(), worldCount);
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), random);
            EXPECT_EQ(pParty->GetGold(), gold);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 6);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_reward_capacity_held_cursor_rows", rows);
}


namespace native_shelf_test {
struct Source {
    const char *map;
    int event;
    int gate;
    int limit;
    int tier;
    int kind; // Mixed, fixed, authored scroll, authored book, random scroll.
    std::array<int, 5> items;
};

// Independent numeric projection of the owned original map scripts, not the Fortune recognizer.
constexpr std::array<Source, 22> sources = {{
    {"d09.blv", 452, 52, 1, 3, 0, {401, 412, 414, 479, 467}},
    {"d09.blv", 453, 39, 1, 0, 1, {744}},
    {"d09.blv", 454, 49, 1, 3, 0, {401, 412, 414, 479, 467}},
    {"d09.blv", 455, 50, 1, 5, 0, {401, 412, 414, 479, 467}},
    {"d09.blv", 456, 51, 1, 2, 0, {401, 412, 414, 479, 467}},
    {"d09.blv", 457, 53, 1, 2, 0, {401, 412, 414, 479, 467}},
    {"d09.blv", 458, 40, 1, 0, 1, {747}},
    {"d20.blv", 452, 39, 3, 5, 2, {368, 357, 346, 335, 302}},
    {"d20.blv", 453, 40, 3, 5, 2, {334, 355, 356, 357, 367}},
    {"d20.blv", 454, 41, 1, 0, 3, {424, 435, 446, 457, 468}},
    {"d20.blv", 455, 42, 1, 0, 3, {401, 412, 411, 423, 434}},
    {"d40.blv", 451, 39, 3, 5, 4, {}}, {"d40.blv", 452, 40, 3, 5, 4, {}},
    {"d40.blv", 454, 41, 3, 5, 4, {}}, {"d40.blv", 456, 42, 3, 5, 4, {}},
    {"d40.blv", 457, 43, 3, 5, 4, {}}, {"d40.blv", 458, 44, 3, 5, 4, {}},
    {"d40.blv", 459, 45, 3, 5, 4, {}}, {"d40.blv", 460, 46, 3, 5, 4, {}},
    {"d40.blv", 461, 47, 3, 5, 4, {}}, {"d40.blv", 462, 48, 3, 5, 4, {}},
    {"d44.blv", 451, 39, 3, 5, 4, {}}
}};

int weight(int id, int tier) {
    const int school = (id - 300) / 11;
    const int rank = (id - 300) % 11;
    if (tier == 2)
        return school < 7 && rank < 7 ? 2 : 0;
    if (tier == 3)
        return school < 7 ? (rank >= 4 && rank < 10 ? 2 : 0) : (rank < 4 ? 1 : 0);
    return school < 7 ? (rank == 10 ? 1 : 0) : (rank >= 4 && rank <= 9 ? (rank >= 7 ? 2 : 1) : 0);
}

int total(int tier) { return tier == 2 ? 98 : tier == 3 ? 92 : 25; }

int selected(int tier, int roll, bool fixed) {
    int cumulative = 0;
    for (int id = 300; id <= 398; ++id) {
        cumulative += weight(id, tier);
        if (cumulative >= roll + fixed)
            return id;
    }
    throw Exception("Original scroll weight fixture exhausted");
}

class Random : public RandomEngine {
 public:
    explicit Random(std::vector<std::pair<int, int>> choices) : _old(grng), _choices(std::move(choices)) { grng = this; }
    ~Random() override { grng = _old; }
    float randomFloat() override { return _old->randomFloat(); }
    int random(int bound) override {
        bounds.push_back(bound);
        if (_next >= _choices.size() || bound != _choices[_next].first)
            throw Exception("Unexpected native shelf draw{} at{}", bound, _next);
        return _choices[_next++].second;
    }
    int peek(int bound) const override {
        if (_next >= _choices.size() || bound != _choices[_next].first)
            throw Exception("Unexpected native shelf peek{} at{}", bound, _next);
        return _choices[_next].second;
    }
    void seed(int value) override { _old->seed(value); }
    bool consumed() const { return _next == _choices.size(); }
    std::vector<int> bounds;
 private:
    RandomEngine *_old;
    std::vector<std::pair<int, int>> _choices;
    size_t _next = 0;
};

void point(EngineController &game, int event) {
    for (int index = 0; index < std::ssize(pIndoor->faces); ++index) {
        const BLVFace &face = pIndoor->faces[index];
        if (face.eventId != event || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            for (int distance : {100, 180, 250, 320}) {
                const Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance, floor + 1);
                if (!pIndoor->GetSector(stand))
                    continue;
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                    180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(index);
                } catch (const Exception &) {
                    continue;
                }
                if (engine->PickMouseForInteraction().pid == Pid::face(index))
                    return;
            }
        }
    }
    throw Exception("No in-range original shelf face for{}", event);
}

MM8ItemRecord record(int id, bool identified = false) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, id);
    result.setRawDword(MM8ItemDword::FLAGS, identified ? 1 : 0);
    return result;
}

std::string bytes(const MM8ItemRecord &item) {
    return std::string(reinterpret_cast<const char *>(item.bytes().data()), item.bytes().size());
}

std::vector<MM8ItemRecord> world() {
    std::vector<MM8ItemRecord> result;
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL)
            result.push_back(ore_test::nativeItem(sprite.containing_item));
    std::ranges::sort(result, {}, bytes);
    return result;
}

void verifySource(const Source &source) {
    const auto &program = engine->_localEventMap;
    const auto &guard = program.instruction(source.event, 0);
    ASSERT_EQ(guard.opcode, EVENT_Compare);
    EXPECT_EQ(guard.data.variable_descr.type, static_cast<EvtVariable>(std::to_underlying(VAR_MapPersistentVariable_0) + source.gate));
    EXPECT_EQ(guard.data.variable_descr.value, source.limit);
    const auto verifyGrant = [&](int step, int id, bool generated) {
        const auto &grant = program.instruction(source.event, step);
        ASSERT_EQ(grant.opcode, generated ? EVENT_GiveItem : EVENT_Add);
        if (generated) {
            EXPECT_EQ(std::to_underlying(grant.data.give_item_descr.treasure_level), source.tier);
            EXPECT_EQ(grant.data.give_item_descr.treasure_type, RANDOM_ITEM_SPELL_SCROLL);
            EXPECT_EQ(std::to_underlying(grant.data.give_item_descr.item_id), id);
        } else {
            EXPECT_EQ(grant.data.variable_descr.type, VAR_PlayerItemInHands);
            EXPECT_EQ(grant.data.variable_descr.value, id);
        }
    };
    if (source.kind == 1) {
        verifyGrant(1, source.items[0], false);
    } else if (source.kind == 0) {
        verifyGrant(2, 0, true);
        for (int edge = 0; edge < 5; ++edge)
            verifyGrant(5 + 2 * edge, source.items[edge], false);
    } else if (source.kind == 4) {
        verifyGrant(3, 0, true);
    } else {
        for (int edge = 0; edge < 5; ++edge)
            verifyGrant(3 + 2 * edge, source.items[edge], source.kind == 2);
    }
}
} // namespace native_shelf_test

GAME_TEST(MM8FortunesTurn, NativeBookshelfCataloguePoolsPrerequisitesAndFullPackDeliveryWorkWithoutFortune) {
    using native_shelf_test::Source;
    using native_shelf_test::Random;
    using native_shelf_test::point;
    using native_shelf_test::record;
    using native_shelf_test::bytes;
    using native_shelf_test::world;
    using native_shelf_test::verifySource;
    using native_shelf_test::sources;
    using native_shelf_test::total;
    using native_shelf_test::selected;
    using native_shelf_test::weight;
    const char *oldFlag = std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    const std::optional<std::string> old = oldFlag ? std::optional<std::string>(oldFlag) : std::nullopt;
    ::unsetenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    MM_AT_SCOPE_EXIT({
        if (old)
            ::setenv("ENROTH_MM8_MONSTER_LOOT_REROLL", old->c_str(), 1);
        else
            ::unsetenv("ENROTH_MM8_MONSTER_LOOT_REROLL");
    });
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    EXPECT_FALSE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    engine->config->debug.NoActors.setValue(true);
    const std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
    pack_test::setOrder(roster, 0); // Declared five occupied native recipients, not recruitment evidence.
    const bool wasPaused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(wasPaused));
    const auto fortune = pParty->mm8Fortune;
    int rows = 0;
    int poolRows = 0;
    std::vector<SpriteObject> sceneSprites;
    const auto input = [&](const Source &source, int beforeGate, int afterGate, int expectedId, bool identified,
                           std::vector<std::pair<int, int>> draws, int conflict) {
        SCOPED_TRACE(fmt::format("{} event{} row{} conflict{}", source.map, source.event, rows, conflict));
        gameTimer->setPaused(false);
        pParty->takeHoldingItem();
        pSpriteObjects = sceneSprites; // Reset earlier declared row fixtures before the measured ownership baseline.
        ASSERT_NO_FATAL_FAILURE(point(game, source.event));
        gameTimer->setPaused(true);
        pParty->takeHoldingItem();
        for (auto &body : pParty->pCharacters) {
            body.inventory.clear(); // Capacity fixture, all50 retained body records are compared below.
            if (conflict == 2)
                while (mm8::addItemById(&body.inventory, static_cast<ItemId>(200), 1)) {}
        }
        engine->_persistentVariables.mapVars[source.gate] = beforeGate;
        Item held;
        const auto heldRecord = record(2, true);
        if (conflict) {
            applyMM8WorldItem(heldRecord, mm8::liveInventoryContext(), &held);
            pParty->setHoldingItem(held);
        }
        const auto before = ore_test::ownedItems(*pParty);
        auto expected = before;
        auto expectedWorld = world();
        const auto gold = pParty->GetGold();
        const auto generated = pParty->mm8GeneratedArtifacts;
        const auto collected = pParty->mm8ArtifactCollection;
        if (expectedId && conflict == 1)
            expected[0].push_back(heldRecord);
        if (expectedId && conflict == 2)
            expectedWorld.push_back(heldRecord);
        std::ranges::sort(expectedWorld, {}, bytes);
        {
            Random random(std::move(draws));
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2);
            EXPECT_TRUE(random.consumed());
        }
        EXPECT_EQ(engine->_persistentVariables.mapVars[source.gate], afterGate);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        EXPECT_EQ(world(), expectedWorld);
        if (expectedId)
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), record(expectedId, identified));
        else if (conflict)
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), heldRecord);
        else
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
        EXPECT_EQ(pParty->mm8Fortune, fortune);
        EXPECT_FALSE(monsterLootPopupOpen());
        ++rows;
    };
    for (const Source &source : sources) {
        gameTimer->setPaused(false);
        pParty->takeHoldingItem();
        game.teleportTo(pMapTable->GetMapInfo(source.map), Vec3f(), 0);
        sceneSprites = pSpriteObjects;
        ASSERT_NO_FATAL_FAILURE(verifySource(source));
        engine->config->gameplay.FixItemGeneration.setValue(true);
        for (int conflict : {0, 1, 2}) {
            if (source.kind == 1) {
                ASSERT_NO_FATAL_FAILURE(input(source, 0, 1, source.items[0], true, {}, conflict));
            } else if (source.kind == 0) {
                for (int outer : {0, 1, 2, 4, 5}) {
                    const bool generated = outer < 3;
                    std::vector<std::pair<int, int>> draws = {{6, outer}};
                    if (generated)
                        draws.emplace_back(total(source.tier), 0);
                    ASSERT_NO_FATAL_FAILURE(input(source, 0, outer == 5 ? 0 : 1,
                        generated ? selected(source.tier, 0, true) : 0, false, draws, conflict));
                }
                for (int edge = 0; edge < 6; ++edge) {
                    ASSERT_NO_FATAL_FAILURE(input(source, 0, edge < 4 ? 1 : 0, edge < 5 ? source.items[edge] : 0,
                        true, {{6, 3}, {6, edge}, {6, edge}}, conflict));
                }
            } else {
                for (int edge = 0; edge < 6; ++edge) {
                    const bool grant = edge < 5;
                    std::vector<std::pair<int, int>> draws = {{6, edge}};
                    if (grant && source.tier)
                        draws.emplace_back(total(source.tier), 0);
                    const int id = grant ? (source.kind == 4 ? selected(source.tier, 0, true) : source.items[edge]) : 0;
                    ASSERT_NO_FATAL_FAILURE(input(source, source.limit - 1, source.limit, id, source.kind == 3, draws, conflict));
                }
            }
            // Native d20/d40/d44 exhausted branches still fall through StatusText to the counter increment.
            const int exhaustedGate = source.kind <= 1 ? source.limit : source.limit + 1;
            ASSERT_NO_FATAL_FAILURE(input(source, source.limit, exhaustedGate, 0, false, {}, conflict));
        }
        pSpriteObjects = sceneSprites;
    }
    for (int tier : {2, 3, 5}) {
        const auto source = *std::ranges::find_if(sources, [tier](const Source &value) { return value.tier == tier && value.kind == 0; });
        gameTimer->setPaused(false);
        pParty->takeHoldingItem();
        game.teleportTo(pMapTable->GetMapInfo(source.map), Vec3f(), 0);
        sceneSprites = pSpriteObjects;
        int sum = 0;
        for (int id = 300; id <= 398; ++id) {
            ASSERT_EQ(pItemTable->items[static_cast<ItemId>(id)].type, ITEM_TYPE_SPELL_SCROLL);
            EXPECT_EQ(pItemTable->items[static_cast<ItemId>(id)].uChanceByTreasureLvl[static_cast<ItemTreasureLevel>(tier)], weight(id, tier));
            sum += weight(id, tier);
        }
        ASSERT_EQ(sum, total(tier));
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (int roll = 0; roll < total(tier); ++roll) {
                ASSERT_NO_FATAL_FAILURE(input(source, 0, 1, selected(tier, roll, fixed), false, {{6, 0}, {total(tier), roll}}, 0));
                ++poolRows;
            }
        }
        pSpriteObjects = sceneSprites;
    }
    testing::Test::RecordProperty("native_shelf_reward_sources", sources.size());
    testing::Test::RecordProperty("native_shelf_actual_input_rows", rows);
    testing::Test::RecordProperty("native_shelf_original_and_fixed_pool_rows", poolRows);
    EXPECT_EQ(poolRows, 430);
}

GAME_TEST(MM8FortunesTurn, UnifiedLaunchFlagAloneRerollsChestAndCorpseLoot) {
    // The unified Fortune launch flag alone should make both chest loot and corpse loot rerollable in one session.
    FortuneLaunch launch;
    ChestOnlyLaunchOff chestOnly;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const Vec3f start = pParty->pos;
    const int startYaw = pParty->_viewYaw * 90 / 512;
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
    auto loot = tapes.custom([] { return chestLoot(0); });
    auto powerStone = tapes.custom([] { return static_cast<bool>(vChests[0].inventory.find(static_cast<ItemId>(618))); });
    auto chestReceipt = tapes.custom([] { return pParty->mm8Fortune.chests.contains("out01.odm:chest:0"); });
    auto corpseOffers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick(); // Record the chest as opened.
    game.pressGuiButton("Chest_Reroll");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.teleportTo(engine->_currentLoadedMapId, start, startYaw); // The three island chests stand where the corpse would spawn.
    const int actor = makeCorpse(game);
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(loot.size(), 2); // As opened, then rerolled.
    EXPECT_EQ(powerStone, tape(true));
    EXPECT_EQ(chestReceipt, tape(true)); // Rerolling keeps the chest eligible until loot leaves it.
    ASSERT_EQ(corpseOffers.size(), 4); // Closed, first preview, rerolled preview, closed.
    const auto taken = *corpseOffers[2];
    EXPECT_EQ(gold.delta(), taken.first);
    EXPECT_EQ(held, tape(ITEM_NULL, taken.second));
}

GAME_TEST(MM8FortunesTurn, CorpseRerollRedrawsGoldAndDropAndTakePaysTheShownGoldOnce) {
    // Rerolling a corpse should redraw both its gold and whether it drops an item. Take should pay the shown gold
    // once, hand over the shown item and remove the corpse.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    pActors[actor].monsterInfo.treasureDropChance = 50; // Declared even drop chance, so rerolls show both outcomes.
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto corpse = actorTapes.aiState(actor);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    for (int i = 0; i < 12; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    const auto shown = offers.filter([](const auto &offer) { return offer.has_value(); });
    const auto shownGold = shown.map([](const auto &offer) { return offer->first; });
    EXPECT_LT(shownGold.min(), shownGold.max());
    EXPECT_TRUE(shown.contains([](const auto &offer) { return offer->second != ITEM_NULL; }));
    EXPECT_TRUE(shown.contains([](const auto &offer) { return offer->second == ITEM_NULL; }));
    ASSERT_FALSE(offers.back().has_value());
    const auto taken = shown.back();
    EXPECT_EQ(gold.size(), 2);
    EXPECT_EQ(gold.delta(), taken->first);
    EXPECT_EQ(held, taken->second == ITEM_NULL ? tape(ITEM_NULL) : tape(ITEM_NULL, taken->second));
    EXPECT_CONTAINS(corpse, Dead);
    EXPECT_EQ(corpse.back(), Removed);
}

GAME_TEST(MM8FortunesTurn, BanditCorpseRerollsDrawFromTheBanditsOwnGoldAndSwordTreasure) {
    // Rerolling a Regnan Bandit's corpse should draw from the bandit's own treasure, gold within its dice and now and
    // then a sword, and Take should pay the shown gold once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *bandit = game.spawnMonster(pParty->pos + forward * 400, static_cast<MonsterId>(10), SPAWN_DUMMY);
    bandit->hp = 1;
    const int actor = bandit->id;
    const MonsterInfo info = bandit->monsterInfo;
    ASSERT_EQ(info.treasureType, RANDOM_ITEM_SWORD);
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto corpse = actorTapes.aiState(actor);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    for (int i = 0; i < 30; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    const auto shown = offers.filter([](const auto &offer) { return offer.has_value(); });
    const auto shownGold = shown.map([](const auto &offer) { return offer->first; });
    const auto shownItems = shown.map([](const auto &offer) { return offer->second; }).filter([](ItemId id) { return id != ITEM_NULL; });
    EXPECT_GE(shownGold.min(), info.goldDiceRolls);
    EXPECT_LE(shownGold.max(), info.goldDiceRolls * info.goldDiceSides);
    EXPECT_LT(shownGold.min(), shownGold.max());
    EXPECT_TRUE(shown.contains([](const auto &offer) { return offer->second == ITEM_NULL; }));
    ASSERT_NE(shownItems.size(), 0u);
    EXPECT_TRUE(std::ranges::all_of(shownItems, [](ItemId id) { return pItemTable->items[id].skill == SKILL_SWORD; }));
    ASSERT_FALSE(offers.back().has_value());
    EXPECT_EQ(gold.size(), 2);
    EXPECT_EQ(gold.delta(), shown.back()->first);
    EXPECT_EQ(corpse.back(), Removed);
}

GAME_TEST(MM8FortunesTurn, MonsterLootSwitchHoldsAPendingCorpseOfferAndLeavesAFreshCorpseNative) {
    // With the Fortune's Turn monster loot switch off, a corpse with a pending offer should only say how to claim it,
    // and a corpse that was never offered should loot natively. Switching back on should show the same pending offer.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(14592, -20736, 257), 0); // Flat ground clear of map models and decorations.
    const int offered = makeCorpse(game);
    Actor *second = game.spawnMonster(pActors[offered].pos + Vec3f(0, 400, 0), static_cast<MonsterId>(4), SPAWN_DUMMY);
    second->hp = 1;
    second->monsterInfo.treasureDropChance = 0;
    const int fresh = second->id;
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto status = tapes.statusBar();
    auto corpses = actorTapes.aiStates({offered, fresh});
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, offered));
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.teleportTo(engine->_currentLoadedMapId, pActors[fresh].pos - Vec3f(400, 0, 0), 0);
    game.pointMouseAtActor(fresh);
    ASSERT_NO_FATAL_FAILURE(killCorpse(game, fresh));
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    ASSERT_FALSE(fortunesTurnSwitchedOn());
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, offered));
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, fresh));
    game.pressGuiButton("MonsterLoot_InGameToggle");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, offered));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(offers.size(), 6); // Closed, first preview, rerolled preview, closed, the same rerolled preview, closed.
    EXPECT_EQ(offers[4], offers[2]);
    EXPECT_CONTAINS(status, "Enable Fortune's Turn monster loot to claim this pending reward.");
    ASSERT_EQ(gold.size(), 3); // The fresh corpse's native gold, then the taken offer's gold.
    EXPECT_GT(gold[1], gold[0]);
    EXPECT_EQ(gold[2] - gold[1], offers[2]->first);
    EXPECT_EQ(corpses.back(), tape(Removed, Removed));
}

GAME_TEST(MM8FortunesTurn, CorpseLootsAtOnceWhileFortunesTurnIsOffAtLaunch) {
    // With Fortune's Turn off at launch, the HUD should show no dice switches, and a clicked corpse should pay its gold
    // at once and be gone, with no offer popup.
    for (bool launched : {true, false}) {
        SCOPED_TRACE(launched);
        test.prepareForNextTest();
        FortuneLaunchFlags flags(launched);
        ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
        const int actor = makeCorpse(game);
        auto switches = tapes.custom([] {
            return std::pair(hudSwitchShown("MonsterLoot_InGameToggle"), hudSwitchShown("OtherLoot_InGameToggle"));
        });
        auto offers = tapes.custom([] { return shownCorpseOffer().has_value(); });
        auto gold = tapes.gold();
        auto corpse = actorTapes.aiState(actor);
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(killCorpse(game, actor));
        ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
        test.stopTaping();

        EXPECT_EQ(switches, tape(std::pair(launched, launched)));
        EXPECT_EQ(offers, launched ? tape(false, true) : tape(false));
        EXPECT_EQ(corpse.back(), launched ? Dead : Removed);
        if (launched) {
            EXPECT_EQ(gold.size(), 1); // Gold waits for Take.
        } else {
            ASSERT_EQ(gold.size(), 2);
            EXPECT_GT(gold.delta(), 0);
        }
    }
}

GAME_TEST(MM8FortunesTurn, ChestOnlyLaunchShowsOnlyTheChestSwitchAndLeavesTheTrashHeapNative) {
    // The chest switch's tooltip left out the ore and Topaz trades it rerolls. A full launch should show both switches,
    // name every reward the chest switch rerolls, and open an offer at the Ravenshore trash heap. A launch with only the
    // legacy chest reroll on should show only the chest switch, name chests alone, and run the heap at once.
    for (bool monsters : {true, false}) {
        SCOPED_TRACE(fmt::format("monsters={}", monsters));
        test.prepareForNextTest();
        FortuneLaunchFlags flags(true, monsters);
        ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
        engine->config->debug.NoActors.setValue(true);
        ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
        auto switches = tapes.custom([] {
            return std::pair(hudSwitchShown("MonsterLoot_InGameToggle"), hudSwitchShown("OtherLoot_InGameToggle"));
        });
        auto status = tapes.statusBar();
        auto offers = tapes.custom([] { return popup() != nullptr; });
        auto heap = tapes.custom([] { return heapEvent(); });
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId != ITEM_NULL; });
        test.startTaping();
        game.tick();

        game.hoverGuiButton("OtherLoot_InGameToggle");
        game.tick();
        ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
        test.stopTaping();

        EXPECT_EQ(switches, tape(std::pair(monsters, true)));
        EXPECT_CONTAINS(status, monsters ?
            "Fortune's Turn: reroll chests, native random rewards, bookshelves, bounties, ore and Topaz trades and "
            "successful weapon enchantments. Monster loot unchanged." :
            "Fortune's Turn: reroll chests. Monster loot unchanged.");
        EXPECT_EQ(offers, monsters ? tape(false, true) : tape(false));
        EXPECT_EQ(held, monsters ? tape(false) : tape(false, true)); // The native heap hands its reward over at once.
        EXPECT_EQ(heap, tape<std::optional<int>>(282, 284));
    }
}

GAME_TEST(MM8FortunesTurn, CorpsePreviewShowsTheNameStatsAndDescriptionOfTheWeapon) {
    // A corpse's weapon offer should show the weapon's identified name, its attack and damage line and its description.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    pActors[actor].monsterInfo.treasureType = RANDOM_ITEM_WEAPON;
    auto texts = tapes.drawnTexts();
    test.startTaping();

    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    ASSERT_NE(popup(), nullptr);
    game.tick(); // The popup is drawn.
    test.stopTaping();

    const Item item = popup()->offer().item;
    ASSERT_EQ(item.type(), ITEM_TYPE_SINGLE_HANDED);
    const std::string &description = pItemTable->items[item.itemId].description;
    ASSERT_FALSE(description.empty());
    const auto drawn = texts.flatten();
    auto shows = [&](const std::string &text) {
        return std::ranges::any_of(drawn, [&](const DrawnText &line) { return line.text == text; });
    };
    EXPECT_TRUE(shows(item.GetIdentifiedName()));
    EXPECT_TRUE(shows(assets->pFontSmallnum->WrapText(description, 424, 0)));
    EXPECT_TRUE(std::ranges::any_of(drawn, [](const DrawnText &line) {
        return line.text.starts_with(fmt::format("{}: +", localization->str(LSTR_ATTACK))) &&
               line.text.find(fmt::format("   {}: ", localization->str(LSTR_DAMAGE))) != std::string::npos;
    }));
}

GAME_TEST(MM8FortunesTurn, PreviewRerollAndTakeLeaveAnItemThatNeedsIdentificationUnidentified) {
    // Showing, rerolling and taking a Fortune preview should never identify an item that needs identification.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    pActors[actor].monsterInfo.treasureType = RANDOM_ITEM_WEAPON; // Declared weapon-only drop.
    const auto needsIdentification = [](const Item &item) {
        return item.itemId != ITEM_NULL && pItemTable->items[item.itemId].identifyAndRepairDifficulty > 0;
    };
    const auto shownNeedsIdentification = [&] { return popup() && needsIdentification(popup()->offer().item); };
    auto shownNeeding = tapes.custom(shownNeedsIdentification);
    auto shownIdentified = tapes.custom([&] { return shownNeedsIdentification() && popup()->offer().item.IsIdentified(); });
    auto heldNeeding = tapes.custom([&] { return needsIdentification(pParty->pPickedItem); });
    auto heldIdentified = tapes.custom([&] { return needsIdentification(pParty->pPickedItem) && pParty->pPickedItem.IsIdentified(); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    for (int i = 0; i < 8; ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    for (int i = 0; i < 20 && !shownNeedsIdentification(); ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    ASSERT_TRUE(shownNeedsIdentification());
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_CONTAINS(shownNeeding, true);
    EXPECT_EQ(shownIdentified, tape(false));
    EXPECT_EQ(heldNeeding, tape(false, true));
    EXPECT_EQ(heldIdentified, tape(false));
}

GAME_TEST(MM8FortunesTurn, OreSmithPreviewRerollAndTakeLeaveAnItemThatNeedsIdentificationUnidentified) {
    // Showing, rerolling and taking an ore smith's Fortune result should never identify an item that needs
    // identification, and the ore should be paid once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 691));
    const auto needsIdentification = [](const Item &item) {
        return item.itemId != ITEM_NULL && pItemTable->items[item.itemId].identifyAndRepairDifficulty > 0;
    };
    const auto shownNeedsIdentification = [&] { return popup() && needsIdentification(popup()->offer().item); };
    auto shownNeeding = tapes.custom(shownNeedsIdentification);
    auto shownIdentified = tapes.custom([&] { return shownNeedsIdentification() && popup()->offer().item.IsIdentified(); });
    auto heldNeeding = tapes.custom([&] { return needsIdentification(pParty->pPickedItem); });
    auto heldIdentified = tapes.custom([&] { return needsIdentification(pParty->pPickedItem) && pParty->pPickedItem.IsIdentified(); });
    auto ore = tapes.custom([] { return ore_test::countItem(*pParty, static_cast<ItemId>(691)); });
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(popup(), nullptr);
    for (int i = 0; i < 20 && !shownNeedsIdentification(); ++i) {
        game.pressGuiButton("MonsterLoot_Reroll");
        game.tick();
    }
    ASSERT_TRUE(shownNeedsIdentification());
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_CONTAINS(shownNeeding, true);
    EXPECT_EQ(shownIdentified, tape(false));
    EXPECT_EQ(heldNeeding, tape(false, true));
    EXPECT_EQ(heldIdentified, tape(false));
    EXPECT_EQ(ore, tape(1, 0));
}

GAME_TEST(MM8FortunesTurn, NativeBookshelfCatalogueOffersRandomRewardsThroughFortuneOnlyWhileOtherLootIsOn) {
    // While Chests & other loot is on, every rewarding shelf with a random reward should offer it through the Fortune
    // popup, drawn from that shelf's own native pool and treasure level. Fixed books, empty draws and exhausted shelves
    // keep their native result. With the switch off every shelf delivers natively.
    using native_shelf_test::Random;
    using native_shelf_test::Source;
    using native_shelf_test::point;
    using native_shelf_test::record;
    using native_shelf_test::selected;
    using native_shelf_test::sources;
    using native_shelf_test::total;
    using native_shelf_test::verifySource;
    using Draws = std::vector<std::pair<int, int>>;
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->gameplay.FixItemGeneration.setValue(true);
    const bool wasPaused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(wasPaused));
    int offerRows = 0;
    int nativeRows = 0;
    const auto click = [&](const Source &source, int gate, Draws draws) {
        gameTimer->setPaused(false);
        ASSERT_NO_FATAL_FAILURE(point(game, source.event));
        gameTimer->setPaused(true);
        engine->_persistentVariables.mapVars[source.gate] = gate; // Declared shelf availability fixture.
        Random random(std::move(draws));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_TRUE(random.consumed());
    };
    const auto nativeRow = [&](const Source &source, int gate, Draws draws, int afterGate, int id, bool identified) {
        const auto receipts = pParty->mm8Fortune;
        ASSERT_NO_FATAL_FAILURE(click(source, gate, std::move(draws)));
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_EQ(engine->_persistentVariables.mapVars[source.gate], afterGate);
        if (id)
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), record(id, identified));
        else
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->mm8Fortune, receipts);
        pParty->takeHoldingItem();
        ++nativeRows;
    };
    const auto expectScrollOffer = [&](const Source &source, int afterGate, int tier) {
        ASSERT_NE(popup(), nullptr);
        const std::string key = popup()->mm8ReceiptKey();
        const auto &receipt = pParty->mm8Fortune.offers.at(key);
        EXPECT_EQ(receipt.kind, mm8::FortuneSource::ClickedRandom);
        EXPECT_EQ(receipt.treasureLevel, tier);
        EXPECT_EQ(receipt.itemType, std::to_underlying(RANDOM_ITEM_SPELL_SCROLL));
        EXPECT_EQ(ore_test::nativeItem(popup()->offer().item), record(selected(tier, 0, true)));
        EXPECT_EQ(engine->_persistentVariables.mapVars[source.gate], afterGate);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        {
            Random random({{total(tier), 1}});
            game.pressGuiButton("MonsterLoot_Reroll");
            game.tick();
            EXPECT_TRUE(random.consumed());
        }
        EXPECT_EQ(ore_test::nativeItem(popup()->offer().item), record(selected(tier, 1, true)));
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), record(selected(tier, 1, true)));
        pParty->takeHoldingItem();
        ++offerRows;
    };
    const auto expectBookOffer = [&](const Source &source, int afterGate, int edge) {
        ASSERT_NE(popup(), nullptr);
        const std::string key = popup()->mm8ReceiptKey();
        const auto &receipt = pParty->mm8Fortune.offers.at(key);
        const std::vector<int32_t> choices = {source.items[0], source.items[1], source.items[2], source.items[3], source.items[4], 0};
        EXPECT_EQ(receipt.kind, mm8::FortuneSource::Bookshelf);
        EXPECT_EQ(receipt.bookshelfChoices, choices);
        EXPECT_EQ(popup()->offer().item.itemId, static_cast<ItemId>(choices[edge]));
        EXPECT_EQ(engine->_persistentVariables.mapVars[source.gate], afterGate);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        const int next = (edge + 1) % 6;
        {
            Random random({{6, next}});
            game.pressGuiButton("MonsterLoot_Reroll");
            game.tick();
            EXPECT_TRUE(random.consumed());
        }
        EXPECT_EQ(popup()->offer().item.itemId, static_cast<ItemId>(choices[next]));
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_TRUE(pParty->mm8Fortune.offers.at(key).consumed);
        if (choices[next])
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), record(choices[next], true));
        else
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        pParty->takeHoldingItem();
        ++offerRows;
    };
    for (const Source &source : sources) {
        if (source.kind == 2)
            continue; // Authored-scroll shelves grant each edge by ID through GiveItem, which has no Fortune route.
        SCOPED_TRACE(fmt::format("{} event{}", source.map, source.event));
        gameTimer->setPaused(false);
        pParty->takeHoldingItem();
        game.teleportTo(pMapTable->GetMapInfo(source.map), Vec3f(), 0);
        ASSERT_NO_FATAL_FAILURE(verifySource(source));
        const int before = source.kind <= 1 ? 0 : source.limit - 1;
        const int after = source.kind <= 1 ? 1 : source.limit;

        engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
        if (source.kind == 1 || source.kind == 3) {
            const Draws draws = source.kind == 1 ? Draws{} : Draws{{6, 0}};
            ASSERT_NO_FATAL_FAILURE(nativeRow(source, before, draws, after, source.items[0], true));
        } else {
            ASSERT_NO_FATAL_FAILURE(nativeRow(source, before, {{6, 0}, {total(source.tier), 0}}, after, selected(source.tier, 0, true), false));
        }

        engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
        if (source.kind == 1) {
            ASSERT_NO_FATAL_FAILURE(nativeRow(source, before, {}, after, source.items[0], true));
        } else if (source.kind == 0) {
            for (int outer : {0, 1, 2}) {
                ASSERT_NO_FATAL_FAILURE(click(source, before, {{6, outer}, {total(source.tier), 0}}));
                ASSERT_NO_FATAL_FAILURE(expectScrollOffer(source, after, source.tier));
            }
            for (int edge = 0; edge < 6; ++edge) {
                ASSERT_NO_FATAL_FAILURE(click(source, before, {{6, 3}, {6, edge}, {6, edge}}));
                ASSERT_NO_FATAL_FAILURE(expectBookOffer(source, edge < 4 ? 1 : 0, edge));
            }
            for (int outer : {4, 5})
                ASSERT_NO_FATAL_FAILURE(nativeRow(source, before, {{6, outer}}, outer == 5 ? 0 : 1, 0, false));
        } else if (source.kind == 3) {
            for (int edge = 0; edge < 6; ++edge) {
                ASSERT_NO_FATAL_FAILURE(click(source, before, {{6, edge}}));
                ASSERT_NO_FATAL_FAILURE(expectBookOffer(source, after, edge));
            }
        } else {
            for (int edge = 0; edge < 5; ++edge) {
                ASSERT_NO_FATAL_FAILURE(click(source, before, {{6, edge}, {total(source.tier), 0}}));
                ASSERT_NO_FATAL_FAILURE(expectScrollOffer(source, after, source.tier));
            }
            ASSERT_NO_FATAL_FAILURE(nativeRow(source, before, {{6, 5}}, after, 0, false));
        }
        // Native d20/d40/d44 exhausted branches still fall through StatusText to the counter increment.
        ASSERT_NO_FATAL_FAILURE(nativeRow(source, source.limit, {}, source.kind <= 1 ? source.limit : source.limit + 1, 0, false));
    }
    for (int tier : {2, 3, 5}) {
        SCOPED_TRACE(fmt::format("tier{} pool", tier));
        const auto source = *std::ranges::find_if(sources, [tier](const Source &value) { return value.tier == tier && value.kind == 0; });
        gameTimer->setPaused(false);
        game.teleportTo(pMapTable->GetMapInfo(source.map), Vec3f(), 0);
        engine->config->gameplay.FixItemGeneration.setValue(true);
        ASSERT_NO_FATAL_FAILURE(click(source, 0, {{6, 0}, {total(tier), 0}}));
        ASSERT_NE(popup(), nullptr);
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixed);
            for (int roll = 0; roll < total(tier); ++roll) {
                Random random({{total(tier), roll}});
                game.pressGuiButton("MonsterLoot_Reroll");
                game.tick();
                EXPECT_TRUE(random.consumed());
                EXPECT_EQ(ore_test::nativeItem(popup()->offer().item), record(selected(tier, roll, fixed))) << roll;
            }
        }
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
        EXPECT_FALSE(monsterLootPopupOpen());
        pParty->takeHoldingItem();
    }
    EXPECT_EQ(offerRows, 112);
    EXPECT_EQ(nativeRows, 63);
}

GAME_TEST(MM8FortunesTurn, IslandRefillRetiresAPendingCorpseOfferAndANewCorpseGetsItsOwn) {
    // A refill takes away a corpse whose offer was left pending. A new corpse should get an offer of its own, and Take
    // should pay that offer once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const MapId island = engine->_currentLoadedMapId;
    ScopedRollback refill(&pMapTable->pInfos[island].respawnIntervalDays, 0u); // The island refills on every visit.
    const int actor = makeCorpse(game);
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv"))); // The temple's entrance.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island)); // The temple's exit to the refilled island.
    const int next = makeCorpse(game);
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, next));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(keys.size(), 5); // None, the first corpse's offer, none, the new corpse's offer, none.
    EXPECT_NE(keys[3], keys[1]);
    ASSERT_EQ(offers.size(), 5);
    EXPECT_EQ(gold.size(), 2);
    EXPECT_EQ(gold.delta(), offers[3]->first);
}

GAME_TEST(MM8FortunesTurn, CorpseExitButtonKeepsTheRerolledOfferForTheNextClick) {
    // Leaving a corpse preview with its Exit button should keep the rerolled offer pending, and the next click on the
    // corpse should reopen that same offer for Take.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeCorpse(game);
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto corpse = actorTapes.aiState(actor);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(offers.size(), 6); // Closed, first preview, rerolled preview, closed, the same rerolled preview, closed.
    EXPECT_EQ(offers[4], offers[2]);
    EXPECT_EQ(gold.size(), 2);
    EXPECT_EQ(gold.delta(), offers[2]->first);
    EXPECT_EQ(held, tape(ITEM_NULL, offers[2]->second));
    EXPECT_EQ(corpse.back(), Removed);
}

GAME_TEST(MM8FortunesTurn, PendingCorpseOfferSurvivesATripIntoTheTempleAndBack) {
    // A rerolled corpse offer left pending should survive a trip into the Abandoned Temple and back. The next click on
    // the corpse should reopen that same offer, and Take should pay it once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const int actor = makeCorpse(game);
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto gold = tapes.gold();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto corpse = tapes.custom([=] {
        const bool here = engine->_currentLoadedMapId == island && static_cast<size_t>(actor) < pActors.size();
        return here ? std::optional(pActors[actor].aiState) : std::nullopt;
    });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(killAndClick(game, actor));
    game.pressGuiButton("MonsterLoot_Reroll");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple)); // The temple's entrance.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island)); // The temple's exit to the island.
    ASSERT_NO_FATAL_FAILURE(clickCorpseInRange(game, actor));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(offers.size(), 6); // Closed, first preview, rerolled preview, closed, the same rerolled preview, closed.
    EXPECT_EQ(offers[4], offers[2]);
    EXPECT_EQ(gold.size(), 2);
    EXPECT_EQ(gold.delta(), offers[2]->first);
    EXPECT_EQ(held, tape(ITEM_NULL, offers[2]->second));
    EXPECT_CONTAINS(corpse, std::optional<AIState>());
    ASSERT_GE(corpse.size(), 2u);
    EXPECT_EQ(corpse[corpse.size() - 2], Dead);
    EXPECT_EQ(corpse.back(), Removed);
}

GAME_TEST(MM8FortunesTurn, PendingBookshelfOfferSurvivesRepeatedClicksExitAndAnOccupiedCursorWithoutRerunningTheShelf) {
    // A pending shelf offer should reopen unchanged after Exit and on repeated clicks, and a Take refused by an occupied
    // cursor should keep it pending. The shelf's own counter and draws should run once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    auto gate = tapes.custom([] { return static_cast<int>(engine->_persistentVariables.mapVars[52]); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return static_cast<int>(pParty->mm8Fortune.offers.size()); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state.
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, exhaustion tail.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_TRUE(random.consumed());
    }
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    for (int click = 0; click < 3; ++click) {
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
        bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
        if (click < 2) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
    game.runGameRoutine([] {
        Item amber;
        mm8::setItemIdIntoNull(&amber, static_cast<ItemId>(180)); // Declared occupied-cursor fixture.
        pParty->setHoldingItem(amber);
    });
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    game.runGameRoutine([] { pParty->takeHoldingItem(); });
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    const auto book = static_cast<ItemId>(401);
    EXPECT_EQ(gate, tape(0, 1));
    EXPECT_EQ(shown, tape<std::optional<ItemId>>(std::nullopt, book, std::nullopt, book, std::nullopt, book, std::nullopt, book, std::nullopt));
    EXPECT_EQ(held, tape(ITEM_NULL, static_cast<ItemId>(180), book));
    EXPECT_EQ(receipts, tape(0, 1));
    EXPECT_CONTAINS(status, "Put away the held item before taking this reward.");
}

GAME_TEST(MM8FortunesTurn, PendingBookshelfOfferSurvivesLeavingTheMapAndComingBack) {
    // A pending shelf offer should survive a trip to another map and back. The next click should reopen the same book
    // without running the shelf again, and Take should hand it over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId dungeon = pMapTable->GetMapInfo("d09.blv");
    game.teleportTo(dungeon, Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    auto gate = tapes.custom([=] {
        return engine->_currentLoadedMapId == dungeon ? std::optional(static_cast<int>(engine->_persistentVariables.mapVars[52])) : std::nullopt;
    });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return static_cast<int>(pParty->mm8Fortune.offers.size()); });
    test.startTaping();
    game.tick(); // Record the initial state.
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, exhaustion tail.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_TRUE(random.consumed());
    }
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("out02.odm"))); // d09's exit.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon)); // The out02 door back into d09.
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    {
        bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    const auto book = static_cast<ItemId>(401);
    EXPECT_EQ(gate, tape<std::optional<int>>(0, 1, std::nullopt, 1));
    EXPECT_EQ(shown, tape<std::optional<ItemId>>(std::nullopt, book, std::nullopt, book, std::nullopt));
    EXPECT_EQ(held, tape(ITEM_NULL, book));
    EXPECT_EQ(receipts, tape(0, 1));
}

GAME_TEST(MM8FortunesTurn, RefillClearsAPendingBookshelfOfferAndTheRestockedShelfMakesAFreshOne) {
    // A pending shelf offer used to stay in the save after its dungeon refilled, where nothing could ever claim it. The
    // refill should clear it, and the next click should run the restocked shelf again for a fresh offer.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId dungeon = pMapTable->GetMapInfo("d09.blv");
    ScopedRollback refill(&pMapTable->pInfos[dungeon].respawnIntervalDays, 0u); // d09 refills on every visit.
    game.teleportTo(dungeon, Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    auto gate = tapes.custom([=] {
        return engine->_currentLoadedMapId == dungeon ? std::optional(static_cast<int>(engine->_persistentVariables.mapVars[52])) : std::nullopt;
    });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto keys = tapes.custom([] {
        std::vector<std::string> result;
        for (const auto &[key, receipt] : pParty->mm8Fortune.offers)
            result.push_back(key);
        return result;
    });
    auto consumed = tapes.custom([] {
        return static_cast<int>(std::ranges::count(pParty->mm8Fortune.offers | std::views::values, true, &mm8::FortuneOffer::consumed));
    });
    test.startTaping();
    game.tick(); // Record the initial state.
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, exhaustion tail.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_TRUE(random.consumed());
    }
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("out02.odm"))); // d09's exit.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon)); // The out02 door back into the refilled d09.
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0});
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        EXPECT_TRUE(random.consumed());
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    const auto book = static_cast<ItemId>(401);
    EXPECT_EQ(gate, tape<std::optional<int>>(0, 1, std::nullopt, 0, 1));
    EXPECT_EQ(shown, tape<std::optional<ItemId>>(std::nullopt, book, std::nullopt, book, std::nullopt));
    EXPECT_EQ(held, tape(ITEM_NULL, book));
    ASSERT_EQ(keys.size(), 4); // None, the first offer, none after the refill, the fresh offer.
    EXPECT_TRUE(keys[0].empty());
    EXPECT_EQ(keys[1].size(), 1u);
    EXPECT_TRUE(keys[2].empty());
    EXPECT_EQ(keys[3].size(), 1u);
    EXPECT_NE(keys[3], keys[1]);
    EXPECT_EQ(consumed, tape(0, 1));
}

GAME_TEST(MM8FortunesTurn, RepeatedRefillsKeepTheSavedReceiptsOfTakenAndAbandonedShelfOffersBounded) {
    // Shelf offers left pending, and taken ones until the next click, used to stay in the save after every refill.
    // However many times d09 refills, the save should hold at most the receipt of the current visit.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId dungeon = pMapTable->GetMapInfo("d09.blv");
    ScopedRollback refill(&pMapTable->pInfos[dungeon].respawnIntervalDays, 0u); // d09 refills on every visit.
    game.teleportTo(dungeon, Vec3f(), 0);
    const size_t empty = mm8::encodeFortuneState({}).size();
    auto gate = tapes.custom([=] {
        return engine->_currentLoadedMapId == dungeon ? std::optional(static_cast<int>(engine->_persistentVariables.mapVars[52])) : std::nullopt;
    });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return static_cast<int>(pParty->mm8Fortune.offers.size()); });
    auto saved = tapes.custom([] { return mm8::encodeFortuneState({.offers = pParty->mm8Fortune.offers}).size(); });
    test.startTaping();
    game.tick(); // Record the initial state.
    for (bool take : {false, true}) {
        for (int visit = 0; visit < 3; ++visit) {
            ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
            {
                bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, exhaustion tail.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick(2); // The shelf event runs on the frame after the click.
                EXPECT_TRUE(random.consumed());
            }
            game.pressGuiButton(take ? "MonsterLoot_Take" : "MonsterLoot_Close");
            game.tick();
            if (take)
                game.runGameRoutine([] { pParty->takeHoldingItem(); }); // Declared empty-cursor fixture for the next Take.
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("out02.odm"))); // d09's exit.
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon)); // The out02 door back into the refilled d09.
        }
    }
    const auto book = static_cast<ItemId>(401);
    EXPECT_EQ(gate, tape<std::optional<int>>(0, 1, std::nullopt, 0, 1, std::nullopt, 0, 1, std::nullopt, 0,
                                             1, std::nullopt, 0, 1, std::nullopt, 0, 1, std::nullopt, 0));
    EXPECT_EQ(shown.count(std::optional(book)), 6);
    EXPECT_EQ(held, tape(ITEM_NULL, book, ITEM_NULL, book, ITEM_NULL, book, ITEM_NULL));
    EXPECT_EQ(receipts, tape(0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0));
    EXPECT_EQ(saved.front(), empty);
    EXPECT_EQ(saved.back(), empty);
    EXPECT_EQ(saved.max(), saved[1]); // Never more than one receipt.
}

GAME_TEST(MM8FortunesTurn, TakenBookshelfOfferStaysTakenThroughAReceiptRoundTripAndATripOutOfTheDungeon) {
    // A taken shelf offer should not pay again after the Fortune receipts go through the save codec, nor after a trip
    // out of d09 and back. Clicking the shelf again should run no draws and leave the receipts as they were.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId dungeon = pMapTable->GetMapInfo("d09.blv");
    game.teleportTo(dungeon, Vec3f(), 0);
    ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
    auto gate = tapes.custom([=] {
        return engine->_currentLoadedMapId == dungeon ? std::optional(static_cast<int>(engine->_persistentVariables.mapVars[52])) : std::nullopt;
    });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return pParty->mm8Fortune.offers; });
    test.startTaping();
    game.tick(); // Record the initial state.
    {
        bookshelf_test::ScopedBookshelfRng random({3, 0, 0}); // Book branch, first book, exhaustion tail.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_TRUE(random.consumed());
    }
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    game.runGameRoutine([] { pParty->takeHoldingItem(); }); // Declared empty-cursor fixture.
    for (bool travel : {false, true}) {
        if (travel) {
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("out02.odm"))); // d09's exit.
            ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, dungeon)); // The out02 door back into d09.
        } else {
            ASSERT_NE(engine->_mm8SessionResources->view().forkContext, nullptr);
            const auto &context = *engine->_mm8SessionResources->view().forkContext;
            Blob bytes;
            encodeMM8ForkState(captureMM8ForkState(*pParty, context), GameTitle::MM8, &bytes);
            MM8ForkState loaded;
            decodeMM8ForkState(bytes, GameTitle::MM8, &loaded);
            pParty->mm8Fortune = {};
            applyMM8ForkState(loaded, context, pParty);
        }
        ASSERT_TRUE(bookshelf_test::pointAtBookshelf(game, 452));
        bookshelf_test::ScopedBookshelfRng random(std::initializer_list<int>{});
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The shelf event runs on the frame after the click.
        EXPECT_EQ(std::ranges::count(random.bounds(), 6), 0);
    }
    const auto book = static_cast<ItemId>(401);
    EXPECT_EQ(gate, tape<std::optional<int>>(0, 1, std::nullopt, 1));
    EXPECT_EQ(shown, tape<std::optional<ItemId>>(std::nullopt, book, std::nullopt));
    EXPECT_EQ(held, tape(ITEM_NULL, book, ITEM_NULL));
    ASSERT_EQ(receipts.size(), 3); // None, the pending offer, the taken offer.
    ASSERT_EQ(receipts[2].size(), 1u);
    EXPECT_TRUE(receipts[2].begin()->second.consumed);
}

GAME_TEST(MM8FortunesTurn, PendingOreSmithOfferSurvivesARefillOfTheSmithsTownAndTakesTheOreOnce) {
    // A pending ore smith offer was lost when the smith's town refilled, along with the ore handed in for it. The offer
    // should survive the refill and reopen at the smith without taking more ore, and Take should hand it over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    const MapId alvar = pMapTable->GetMapInfo(ore_test::providers[0].map);
    ScopedRollback refill(&pMapTable->pInfos[alvar].respawnIntervalDays, 0u); // Alvar refills on every visit.
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, 691));
    auto generation = tapes.custom([=] {
        return engine->_currentLoadedMapId == alvar ? std::optional(pOutdoor->ddm.respawnCount) : std::nullopt;
    });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto ore = tapes.custom([] { return ore_test::countItem(*pParty, static_cast<ItemId>(691)); });
    auto receipts = tapes.custom([] { return static_cast<int>(pParty->mm8Fortune.offers.size()); });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyBagOre(game, 0, 691)); // A second ore, which a repeated payment would take.
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 502, pMapTable->GetMapInfo("d12.blv"))); // Alvar's door into the Ogre Fortress.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, alvar)); // The fortress's exit to the refilled Alvar.
    ASSERT_NO_FATAL_FAILURE(ore_test::enter(game));
    ASSERT_NO_FATAL_FAILURE(ore_test::request(game));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(generation.size(), 3); // Alvar, the fortress, the refilled Alvar.
    EXPECT_EQ(generation[1], std::optional<int>());
    EXPECT_EQ(generation[2], *generation[0] + 1);
    ASSERT_EQ(keys.size(), 5); // None, the offer, none, the same offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_EQ(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(shown[3], shown[1]);
    EXPECT_EQ(held, tape(static_cast<ItemId>(691), ITEM_NULL, *shown[1]));
    EXPECT_EQ(ore, tape(1, 0, 1));
    EXPECT_EQ(receipts, tape(0, 1, 0));
    EXPECT_EQ(gold.size(), 1);
}

GAME_TEST(MM8FortunesTurn, PendingTopazTradeAtTheMurmurwoodsTreeSurvivesARefillAndTakesTheTopazOnce) {
    // A Topaz handed to the Murmurwoods tree was lost, along with its pending offer, when Murmurwoods refilled. The
    // offer should survive the refill and reopen at the tree without taking another Topaz, and Take should hand it over
    // once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    const MapId woods = pMapTable->GetMapInfo("out07.odm");
    const ItemId topaz = static_cast<ItemId>(182);
    ScopedRollback refill(&pMapTable->pInfos[woods].respawnIntervalDays, 0u); // Murmurwoods refills on every visit.
    game.teleportTo(woods, Vec3f(-9754, -10226, 1890), 0); // Where the Temple of the Sun's exit arrives.
    const auto found = std::ranges::find(pLevelDecorations, 455, &LevelDecoration::uEventID);
    ASSERT_NE(found, pLevelDecorations.end());
    const int tree = found - pLevelDecorations.begin();
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, std::to_underlying(topaz)));
    auto generation = tapes.custom([=] {
        return engine->_currentLoadedMapId == woods ? std::optional(pOutdoor->ddm.respawnCount) : std::nullopt;
    });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topazes = tapes.custom([=] { return ore_test::countItem(*pParty, topaz); });
    auto receipts = tapes.custom([] { return static_cast<int>(pParty->mm8Fortune.offers.size()); });
    auto gold = tapes.gold();
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyBagOre(game, 0, std::to_underlying(topaz))); // A second Topaz, which a repeated payment would take.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d22.blv"))); // The Temple of the Sun's door.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, woods)); // The temple's exit to the refilled Murmurwoods.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    ASSERT_EQ(generation.size(), 3); // Murmurwoods, the temple, the refilled Murmurwoods.
    EXPECT_EQ(generation[1], std::optional<int>());
    EXPECT_EQ(generation[2], *generation[0] + 1);
    ASSERT_EQ(keys.size(), 5); // None, the offer, none, the same offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_EQ(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(shown[3], shown[1]);
    EXPECT_EQ(held, tape(topaz, ITEM_NULL, *shown[1]));
    EXPECT_EQ(topazes, tape(1, 0, 1));
    EXPECT_EQ(receipts, tape(0, 1, 0));
    EXPECT_EQ(gold.size(), 1);
}

GAME_TEST(MM8FortunesTurn, PendingTrashHeapOfferSurvivesATripIntoTheMerchantHouseAndBack) {
    // A trash heap offer left pending should survive a trip from Ravenshore into the Merchant House of Alvar and back.
    // The next click on the emptied heap should reopen that same offer, and Take should hand it over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto heap = tapes.custom([] { return heapEvent(); });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return receiptKeys(); });
    auto consumed = tapes.custom([] { return consumedReceipts(); });
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, pMapTable->GetMapInfo("d09.blv"))); // The out02 door into d09.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, ravenshore)); // d09's exit.
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(heap, tape<std::optional<int>>(282, 284, std::nullopt, 284));
    ASSERT_EQ(keys.size(), 5); // None, the offer, none, the same offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_EQ(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(shown[3], shown[1]);
    EXPECT_EQ(held, tape(ITEM_NULL, *shown[1]));
    EXPECT_EQ(receipts, tape(std::vector<std::string>(), std::vector{keys[1]}));
    EXPECT_EQ(consumed, tape(0, 1));
}

GAME_TEST(MM8FortunesTurn, RefillRetiresAPendingTrashHeapOfferAndTheRestockedHeapMakesAFreshOne) {
    // A refill of Ravenshore restocks its trash heap. It should retire the offer left pending at the heap, and the next
    // click should run the restocked heap for a fresh offer that Take hands over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto heap = tapes.custom([] { return heapEvent(); });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return receiptKeys(); });
    auto consumed = tapes.custom([] { return consumedReceipts(); });
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, pMapTable->GetMapInfo("d09.blv"))); // The out02 door into d09.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, ravenshore)); // d09's exit to the refilled Ravenshore.
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(heap, tape<std::optional<int>>(282, 284, std::nullopt, 282, 284));
    ASSERT_EQ(keys.size(), 5); // None, the first offer, none, the fresh offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_FALSE(keys[3].empty());
    EXPECT_NE(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(held, tape(ITEM_NULL, *shown[3]));
    EXPECT_EQ(receipts, tape(std::vector<std::string>(), std::vector{keys[1]}, std::vector<std::string>(), std::vector{keys[3]}));
    EXPECT_EQ(consumed, tape(0, 1));
}

GAME_TEST(MM8FortunesTurn, PendingTrashHeapOfferWaitsWhileOtherLootIsOffAndReopensWhenItIsBackOn) {
    // With Fortune's Turn other loot switched off, a click on the emptied trash heap should keep its pending offer and
    // ask for the switch. Switching it back on should reopen that same offer, and Take should hand it over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    auto heap = tapes.custom([] { return heapEvent(); });
    auto switched = tapes.custom([] { return otherLootRerollSwitchedOn(); });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto receipts = tapes.custom([] { return receiptKeys(); });
    auto consumed = tapes.custom([] { return consumedReceipts(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(heap, tape<std::optional<int>>(282, 284));
    EXPECT_EQ(switched, tape(true, false, true));
    ASSERT_EQ(keys.size(), 5); // None, the offer, none while switched off, the same offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_EQ(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(shown[3], shown[1]);
    EXPECT_EQ(held, tape(ITEM_NULL, *shown[1]));
    EXPECT_EQ(receipts, tape(std::vector<std::string>(), std::vector{keys[1]}));
    EXPECT_EQ(consumed, tape(0, 1));
    EXPECT_CONTAINS(status, "Enable Fortune's Turn other loot to claim this pending reward.");
}

GAME_TEST(MM8FortunesTurn, PendingTopazTradeWaitsWhileOtherLootIsOffAndLeavesASecondTopazInHand) {
    // With Fortune's Turn other loot switched off, a click on the Murmurwoods tree with a pending Topaz trade should
    // keep the offer, ask for the switch and leave a second Topaz in hand. Switching it back on should reopen that same
    // offer, and Take should hand it over once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    const ItemId topaz = static_cast<ItemId>(182);
    const int tree = murmurwoodsTree(game);
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, std::to_underlying(topaz)));
    auto switched = tapes.custom([] { return otherLootRerollSwitchedOn(); });
    auto keys = tapes.custom([] { return popup() ? popup()->mm8ReceiptKey() : std::string(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto topazes = tapes.custom([=] { return ore_test::countItem(*pParty, topaz); });
    auto receipts = tapes.custom([] { return receiptKeys(); });
    auto consumed = tapes.custom([] { return consumedReceipts(); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Close");
    game.tick();
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::supplyHeldOre(game, std::to_underlying(topaz))); // A second Topaz, which a repeated trade would take.
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickDecoration(game, tree));
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();
    EXPECT_EQ(switched, tape(true, false, true));
    ASSERT_EQ(keys.size(), 5); // None, the offer, none while switched off, the same offer, none.
    EXPECT_FALSE(keys[1].empty());
    EXPECT_EQ(keys[3], keys[1]);
    ASSERT_EQ(shown.size(), 5);
    EXPECT_EQ(shown[3], shown[1]);
    EXPECT_EQ(held, tape(topaz, ITEM_NULL, topaz, ITEM_NULL, *shown[1]));
    EXPECT_EQ(topazes, tape(1, 0, 1));
    EXPECT_EQ(receipts, tape(std::vector<std::string>(), std::vector{keys[1]}));
    EXPECT_EQ(consumed, tape(0, 1));
    EXPECT_CONTAINS(status, "Enable Fortune's Turn other loot to claim this pending reward.");
}

GAME_TEST(MM8FortunesTurn, TakenTrashHeapOfferIsTheItemTheHeapGivesWithOtherLootOff) {
    // With Fortune's Turn other loot on, Take at the Ravenshore trash heap should hand over exactly the item the heap
    // hands over with other loot off, when both clicks start from the same random state.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    md::perception(true, true); // A hero without the heap's skill falls sick, and the second click would find a sick hero.
    auto *random = application->component<EngineRandomComponent>();
    unsigned char &heapState = engine->_persistentVariables.decorVars[pLevelDecorations[md::trashIndex].eventVarId];
    const unsigned char stocked = heapState;
    auto heap = tapes.custom([] { return heapEvent(); });
    auto switched = tapes.custom([] { return otherLootRerollSwitchedOn(); });
    auto shown = tapes.custom([] { return popup() ? std::optional(popup()->offer().item.itemId) : std::nullopt; });
    auto held = tapes.custom([] { return ore_test::nativeItem(pParty->pPickedItem); });
    auto consumed = tapes.custom([] { return consumedReceipts(); });
    test.startTaping();
    game.tick(); // Record the initial state.
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    game.pointMouseAtDecoration(md::trashIndex);
    const GameplayRandomState start = random->captureGameplayState();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    game.pressGuiButton("OtherLoot_InGameToggle");
    game.tick();
    heapState = stocked; // Restock the heap.
    game.pointMouseAtDecoration(md::trashIndex);
    random->restoreGameplayState(start);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_NE(popup(), nullptr);
    game.pressGuiButton("MonsterLoot_Take");
    game.tick();

    EXPECT_EQ(heap, tape<std::optional<int>>(282, 284, 282, 284));
    EXPECT_EQ(switched, tape(true, false, true));
    ASSERT_EQ(held.size(), 4); // Empty, the heap's own item, stashed, the taken offer.
    EXPECT_EQ(held[3], held[1]);
    ASSERT_EQ(shown.size(), 3); // None, the offer, none.
    EXPECT_EQ(shown[1], static_cast<ItemId>(held[1].rawDword(MM8ItemDword::NUMBER)));
    EXPECT_EQ(consumed, tape(0, 1));
}

GAME_TEST(MM8FortunesTurn, RetainedTierSixCorpseRerollsAfterRefill) {
    // A tier-six monster's corpse whose loot nobody looked at stays through a refill. Its popup still rolls the loot
    // when the party opens it, rerolls to an artifact and gives it once.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeArtifactCorpse(game);
    auto corpses = tapes.custom([] { return retainedCorpse() >= 0; });
    auto offers = tapes.custom([] { return shownCorpseOffer(); });
    auto owned = tapes.totalItemCount(static_cast<ItemId>(531));
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(killCorpse(game, actor));
    ASSERT_NO_FATAL_FAILURE(refillIsland(game));
    ASSERT_NO_FATAL_FAILURE(rerollRetainedCorpseToArtifact(game));

    EXPECT_EQ(corpses, tape(false, true, false, true, false));
    ASSERT_EQ(offers.size(), 4);
    EXPECT_EQ(offers[2]->second, static_cast<ItemId>(531));
    EXPECT_EQ(offers.back(), std::nullopt);
    EXPECT_EQ(owned, tape(0, 1));
}

GAME_TEST(MM8ArtifactCorpseProfile, DISABLED_WriteProfile) {
    // A tier-six corpse that was not looted had no record to reload after saving the game.
    FortuneLaunch launch;
    ASSERT_NO_FATAL_FAILURE(createFortuneHero(game));
    const int actor = makeArtifactCorpse(game);
    auto rolled = tapes.custom([=] { return pActors.at(actor).items[2].itemId; });
    auto state = actorTapes.aiState(actor);
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(killCorpse(game, actor));
    EXPECT_EQ(rolled, tape(ITEM_NULL));
    EXPECT_EQ(state.back(), Dead);
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
}

GAME_TEST(MM8ArtifactCorpseProfile, DISABLED_VerifyProfile) {
    // The saved corpse survives a fresh load and an island refill, then its popup rerolls to the artifact once.
    FortuneLaunch launch;
    constexpr ItemId artifact = static_cast<ItemId>(531);
    const auto checkpoint = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *checkpoint));
    auto corpses = tapes.custom([] { return retainedCorpse() >= 0; });
    auto owned = tapes.totalItemCount(artifact);
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(refillIsland(game));
    ASSERT_NO_FATAL_FAILURE(rerollRetainedCorpseToArtifact(game));

    EXPECT_EQ(corpses, tape(true, false, true, false));
    EXPECT_EQ(owned, tape(0, 1));
}
