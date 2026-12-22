#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Outdoor.h"
#include "GUI/MM8HudLayout.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "GUI/UI/Houses/Shops.h"

namespace {
class AcquisitionMods {
 public:
    AcquisitionMods() {
        for (size_t i = 0; i < names.size(); ++i) {
            if (const char *value = std::getenv(names[i]))
                previous[i] = value;
            ::setenv(names[i], i == 0 ? "1" : "0", 1);
        }
    }
    ~AcquisitionMods() {
        for (size_t i = 0; i < names.size(); ++i) {
            if (previous[i])
                ::setenv(names[i], previous[i]->c_str(), 1);
            else
                ::unsetenv(names[i]);
        }
    }
 private:
    static constexpr std::array names = {"ENROTH_MM8_ALL_ARTIFACTS", "ENROTH_MM8_MONSTER_LOOT_REROLL",
        "ENROTH_MM8_CHEST_REROLL", "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"};
    std::array<std::optional<std::string>, names.size()> previous;
};

void createHero(EngineController &game) {
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_EQ(pParty->pCharacters.size(), 1u);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_FALSE(mm8::mods::allArtifactsEnabled(GameTitle::MM7));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
}

Item generatedArtifact(EngineController &game) {
    Item item;
    game.runGameRoutine([&] {
        // Declared native ledger and RNG fixture: every artifact but 500 and 501 is generated.
        pParty->mm8GeneratedArtifacts.fill(true);
        pParty->mm8GeneratedArtifacts[0] = false;
        pParty->mm8GeneratedArtifacts[1] = false;
        auto *random = application->component<EngineRandomComponent>();
        const auto previous = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, UINT32_MAX});
        ASSERT_TRUE(item.GenerateArtifact()); // Genuine native pool selection and InitSpecial; never a receipt fixture.
        const int index = mm8::artifactCollectionIndex(item.itemId);
        ASSERT_GE(index, 0);
        ASSERT_TRUE(pParty->mm8ArtifactCollection.initialized);
        ASSERT_FALSE(pParty->mm8ArtifactCollection.collected[index]);
        ASSERT_EQ(ore_test::countItem(*pParty, item.itemId), 0);
        // Opaque transfer canaries are supplied explicitly after generation. The producer's mechanics stay unchanged.
        auto raw = ore_test::nativeItem(item);
        raw.setRawDword(MM8ItemDword::FLAGS, raw.rawDword(MM8ItemDword::FLAGS) | 0x80000001u);
        raw.setRawByte(MM8ItemByte::PADDING, 0xA7);
        applyMM8WorldItem(raw, mm8::liveInventoryContext(), &item);
        EXPECT_EQ(std::ranges::count(pParty->mm8GeneratedArtifacts, false), 1); // Only 501 is left to roll.
    });
    return item;
}

void fillPack() {
    // Declared physical-space fixture; amber is one native inventory cell and is not an artifact.
    while (mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(180))) {}
}

void expectPhysicalAcquisition(const Item &expected, const mm8::ArtifactCollectionState &before) {
    // Check the already-initialized history immediately after input, before a generation/adoption helper can run.
    auto acquired = before;
    const int index = mm8::artifactCollectionIndex(expected.itemId);
    ASSERT_GE(index, 0);
    ASSERT_FALSE(before.collected[index]);
    acquired.collected[index] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection, acquired);
    EXPECT_EQ(ore_test::countItem(*pParty, expected.itemId), 1);
    const Item *owned = nullptr;
    if (pParty->pPickedItem.itemId == expected.itemId) {
        owned = &pParty->pPickedItem;
    } else {
        const auto entry = pParty->pCharacters[0].inventory.find(expected.itemId);
        ASSERT_TRUE(entry);
        owned = entry.get();
    }
    EXPECT_EQ(ore_test::nativeItem(*owned), ore_test::nativeItem(expected));
    EXPECT_TRUE(pParty->mm8Fortune.offers.empty());
}

void loseAndProveUnavailable(EngineController &game, const Item &expected) {
    const auto acquired = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    const int index = mm8::artifactCollectionIndex(expected.itemId);
    ASSERT_GE(index, 0);
    ASSERT_TRUE(acquired.collected[index]);
    ASSERT_TRUE(generated[index]);
    ASSERT_EQ(ore_test::countItem(*pParty, expected.itemId), 1);
    // Explicit item-loss fixture, not player disposal input: history must survive regardless of physical possession.
    Item lost;
    if (pParty->pPickedItem.itemId == expected.itemId) {
        lost = pParty->takeHoldingItem();
    } else {
        const auto entry = pParty->pCharacters[0].inventory.find(expected.itemId);
        ASSERT_TRUE(entry);
        lost = pParty->pCharacters[0].inventory.take(entry);
    }
    EXPECT_EQ(ore_test::nativeItem(lost), ore_test::nativeItem(expected));
    EXPECT_EQ(ore_test::countItem(*pParty, expected.itemId), 0);
    EXPECT_EQ(pParty->mm8ArtifactCollection, acquired);
    game.runGameRoutine([&] {
        auto *random = application->component<EngineRandomComponent>();
        const auto previous = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, UINT32_MAX});
        Item next;
        ASSERT_TRUE(next.GenerateArtifact());
        EXPECT_NE(next.itemId, lost.itemId); // The same first-available roll cannot reopen the acquired-and-lost item.
        const int nextIndex = mm8::artifactCollectionIndex(next.itemId);
        ASSERT_GE(nextIndex, 0);
        EXPECT_FALSE(acquired.collected[nextIndex]);
        EXPECT_EQ(pParty->mm8ArtifactCollection, acquired); // An unclaimed generation is not a collection event.
        auto reserved = generated;
        reserved[nextIndex] = true;
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, reserved); // The lost artifact stays generated, and the new one joins it.
    });
}

Pointi pointAtArtifactPixel(EngineController &game, int sprite) {
    // A native item's descriptor center need not intersect its opaque art. Use the actual submitted billboard,
    // matching Vis::IsPointInsideD3DBillboard's texture coordinates, then let the normal picker validate the pixel.
    const Pid target = Pid::sprite(sprite);
    for (unsigned i = 0; i < render->uNumBillboardsToDraw; ++i) {
        const auto *billboard = render->pSortedBillboardRenderListD3D[i];
        if (!billboard || billboard->sParentBillboardID < 0 ||
            pBillboardRenderList[billboard->sParentBillboardID].object_pid != target)
            continue;
        const auto &rgba = billboard->texture->rgba();
        const auto origin = billboard->pQuads[0].pos;
        const float width = billboard->pQuads[3].pos.x - origin.x;
        const float height = billboard->pQuads[1].pos.y - origin.y;
        for (int y = 0; y < rgba.height(); ++y) {
            for (int x = 0; x < rgba.width(); ++x) {
                if (rgba[y][x] == Color())
                    continue;
                const Pointi point(std::lround(origin.x + width * (x + 0.5f) / rgba.width()),
                                   std::lround(origin.y + height * (y + 0.5f) / rgba.height()));
                if (!mm8HudViewport.contains(point))
                    continue;
                const auto picked = engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(),
                    point.x, point.y, &vis_anything_filter, &vis_face_filter);
                if (picked.pid != target || picked.depth >= engine->config->gameplay.MouseInteractionDepth.value())
                    continue;
                game.moveMouse(point);
                game.tick();
                ASSERT_EQ(engine->PickMouseForTargeting().pid, target);
                return point;
            }
        }
    }
    throw Exception("Native artifact billboard has no visible, in-range opaque pickup pixel");
}

void openDaggerWoundChest(EngineController &game) {
    // The authored face opens native chest0; only its later supplied content is a test fixture.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_EQ(chestWindow(), 0);
}

void enterWeaponShop(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(1));
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}
} // namespace

GAME_TEST(MM8ArtifactAcquisitions, GroundInputRecordsPackAndFullPackCursorFallbackBeforeLoss) {
    AcquisitionMods mods;
    for (bool full : {false, true}) {
        SCOPED_TRACE(full);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHero(game));
        if (full)
            fillPack();
        const Item artifact = generatedArtifact(game);
        const auto collection = pParty->mm8ArtifactCollection;
        const auto generated = pParty->mm8GeneratedArtifacts;
        const auto gold = pParty->GetGold();
        // Declared ground/camera fixture. The artifact's native128px art is larger than its64-unit descriptor;
        // the gold control's120-unit placement plus descriptor-center cross probes did not hit its opaque pixels.
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0, -15);
        const bool wasPaused = gameTimer->isPaused();
        gameTimer->setPaused(true); // Keep the native ground item stable while queued mouse events are processed.
        MM_AT_SCOPE_EXIT(gameTimer->setPaused(wasPaused));
        SpriteObject object;
        object.containing_item = artifact;
        object.spriteId = pItemTable->items[artifact.itemId].spriteId;
        object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
        object.vPosition = pParty->pos + Vec3f(384, 0, 24);
        bool onWater = false;
        int groundFace = 0;
        object.vPosition.z = ODM_GetFloorLevel(object.vPosition, &onWater, &groundFace) + 1;
        ASSERT_FALSE(onWater);
        const int sprite = object.Create(0, 0, 0, 0);
        ASSERT_GE(sprite, 0);
        game.tick();
        ASSERT_NE(pSpriteObjects[sprite].uObjectDescID, 0);
        ASSERT_EQ(pParty->mm8ArtifactCollection, collection); // World placement and display have not collected it.
        ASSERT_TRUE(pSpriteObjects[sprite].HasSprite());
        ASSERT_FALSE(pSpriteObjects[sprite].IsUnpickable());
        const Pointi pickup = pointAtArtifactPixel(game, sprite);
        gameTimer->setPaused(wasPaused); // The actual viewport click uses the original live clock policy.
        game.pressAndReleaseButton(BUTTON_LEFT, pickup);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(expectPhysicalAcquisition(artifact, collection));
        EXPECT_EQ(pSpriteObjects[sprite].uObjectDescID, 0);
        EXPECT_EQ(pParty->pPickedItem.itemId, full ? artifact.itemId : ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        if (!full) {
            game.pressAndReleaseButton(BUTTON_LEFT); // Empty-cursor retry cannot duplicate the consumed source.
            game.tick();
            EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 1);
            EXPECT_EQ(pParty->GetGold(), gold);
        }
        ASSERT_NO_FATAL_FAILURE(loseAndProveUnavailable(game, artifact));
        if (full) {
            // Clicking empty world while holding an item can legitimately drop it. Retry only after the explicit
            // loss fixture has cleared the cursor, so this assertion tests source exhaustion, not drop semantics.
            game.pressAndReleaseButton(BUTTON_LEFT, pickup);
            game.tick();
            EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 0);
            EXPECT_EQ(pParty->GetGold(), gold);
        }
    }
}

GAME_TEST(MM8ArtifactAcquisitions, NativeChestGrabRecordsPackAndFullPackCursorFallbackBeforeLoss) {
    AcquisitionMods mods;
    for (bool full : {false, true}) {
        SCOPED_TRACE(full);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHero(game));
        ASSERT_NO_FATAL_FAILURE(openDaggerWoundChest(game));
        if (full)
            fillPack();
        const Item artifact = generatedArtifact(game);
        const auto collection = pParty->mm8ArtifactCollection;
        const auto generated = pParty->mm8GeneratedArtifacts;
        const auto gold = pParty->GetGold();
        // Explicit single-item stock fixture; the native door, open window and Space grab remain ordinary input.
        auto &chest = vChests[0].inventory;
        chest.clear();
        ASSERT_TRUE(chest.add(Pointi(0, 0), artifact));
        ASSERT_EQ(pParty->mm8ArtifactCollection, collection);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(expectPhysicalAcquisition(artifact, collection));
        EXPECT_FALSE(chest.find(artifact.itemId));
        EXPECT_EQ(pParty->pPickedItem.itemId, full ? artifact.itemId : ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 1);
        EXPECT_EQ(pParty->GetGold(), gold);
        if (full) {
            const auto acquired = pParty->mm8ArtifactCollection;
            const auto pack = ore_test::ownedItems(*pParty);
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // Native portrait/body destination refuses the full pack.
            game.tick();
            EXPECT_EQ(current_screen_type, SCREEN_CHEST_INVENTORY);
            EXPECT_EQ(pParty->pPickedItem.itemId, artifact.itemId);
            EXPECT_EQ(ore_test::ownedItems(*pParty), pack);
            EXPECT_EQ(pParty->mm8ArtifactCollection, acquired); // Cursor acquisition was already final, not deferred.
            EXPECT_EQ(pParty->GetGold(), gold);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            EXPECT_EQ(current_screen_type, SCREEN_CHEST);
        }
        ASSERT_NO_FATAL_FAILURE(loseAndProveUnavailable(game, artifact));
    }
}

GAME_TEST(MM8ArtifactAcquisitions, NativeShopBanksRefusePoorOrFullPackAndRecordOnlyThePaidPurchase) {
    AcquisitionMods mods;
    for (bool special : {false, true}) {
        SCOPED_TRACE(special);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHero(game));
        ASSERT_NO_FATAL_FAILURE(enterWeaponShop(game));
        currentLocationInfo().reputation = 0;
        pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::none());
        const std::string option = special ? "HouseDialogue_Option1" : "HouseDialogue_Option0";
        game.pressGuiButton(option);
        game.tick(); // Native generators/deadline establish both banks before the declared artifact slot override.
        const Item artifact = generatedArtifact(game);
        const auto collection = pParty->mm8ArtifactCollection;
        const auto generated = pParty->mm8GeneratedArtifacts;
        const HouseId house = static_cast<HouseId>(1);
        auto &bank = special ? pParty->specialItemsInShops[house] : pParty->standartItemsInShops[house];
        bank[0] = artifact; // Supplied artifact stock is explicit; there is no claim this native shop rolled it.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressGuiButton(option);
        game.tick();
        const auto deadline = pParty->PartyTimes.shopNextRefreshTime[house];
        const auto stock = bank;
        const int fee = PriceCalculator::itemBuyingPriceForPlayer(&pParty->pCharacters[0], artifact.GetValue(), houseTable[house].fPriceMultiplier);
        ASSERT_GT(fee, 0);
        GraphicsImage *icon = shop_ui_items_in_store[0];
        ASSERT_NE(icon, nullptr);
        const Pointi point(60, weaponYPos[0] + 30 + icon->height() / 2);
        ASSERT_EQ(pParty->mm8ArtifactCollection, collection);
        const auto click = [&] {
            game.moveMouse(point);
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, point);
            game.tick();
        };
        const auto expectRefused = [&] {
            EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
            EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 0);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
            for (size_t slot = 0; slot < bank.size(); ++slot)
                EXPECT_EQ(ore_test::nativeItem(bank[slot]), ore_test::nativeItem(stock[slot])) << slot;
            EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
        };
        pParty->SetGold(fee - 1);
        click();
        expectRefused();
        EXPECT_EQ(pParty->GetGold(), fee - 1);
        pParty->SetGold(fee);
        fillPack();
        click();
        expectRefused();
        EXPECT_EQ(pParty->GetGold(), fee);
        pParty->pCharacters[0].inventory.clear(); // Explicitly free space, never insert the artifact into the body.
        click();
        ASSERT_NO_FATAL_FAILURE(expectPhysicalAcquisition(artifact, collection));
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(bank[0].itemId, ITEM_NULL);
        auto resetStock = ore_test::nativeItem(artifact);
        resetStock.reset();
        EXPECT_EQ(ore_test::nativeItem(bank[0]), resetStock); // Native reset preserves MAX/padding, clears the source.
        for (size_t slot = 1; slot < bank.size(); ++slot)
            EXPECT_EQ(ore_test::nativeItem(bank[slot]), ore_test::nativeItem(stock[slot])) << slot;
        EXPECT_EQ(pParty->PartyTimes.shopNextRefreshTime[house], deadline);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
        click();
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 1);
        ASSERT_NO_FATAL_FAILURE(loseAndProveUnavailable(game, artifact));
    }
}


GAME_TEST(MM8ArtifactAcquisitions, HeldCursorGroundClickConservesBothRecordsUntilActualPortraitTransferAllowsPickup) {
    AcquisitionMods mods;
    ASSERT_NO_FATAL_FAILURE(createHero(game));
    const Item artifact = generatedArtifact(game);
    const auto collection = pParty->mm8ArtifactCollection;
    const auto generated = pParty->mm8GeneratedArtifacts;
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0, -15);
    const bool wasPaused = gameTimer->isPaused();
    gameTimer->setPaused(true);
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(wasPaused));
    SpriteObject object;
    object.containing_item = artifact;
    object.spriteId = pItemTable->items[artifact.itemId].spriteId;
    object.uObjectDescID = pObjectTable->ObjectIDByItemID(object.spriteId);
    object.vPosition = pParty->pos + Vec3f(384, 0, 24);
    bool onWater = false;
    int groundFace = 0;
    object.vPosition.z = ODM_GetFloorLevel(object.vPosition, &onWater, &groundFace) + 1;
    ASSERT_FALSE(onWater);
    const int sprite = object.Create(0, 0, 0, 0);
    ASSERT_GE(sprite, 0);
    game.tick();
    const Pointi pickup = pointAtArtifactPixel(game, sprite);
    MM8ItemRecord held;
    held.setRawDword(MM8ItemDword::NUMBER, 1);
    held.setRawDword(MM8ItemDword::FLAGS, 0x40000001);
    held.setRawByte(MM8ItemByte::MAX_CHARGES, 13);
    held.setRawByte(MM8ItemByte::OWNER, 201);
    held.setRawByte(MM8ItemByte::PADDING, 0xA6);
    Item cursor;
    applyMM8WorldItem(held, mm8::liveInventoryContext(), &cursor);
    pParty->setHoldingItem(cursor); // Declared second-item provenance. Its transfer still uses ordinary input.
    const auto before = ore_test::ownedItems(*pParty);
    const auto ground = ore_test::nativeItem(artifact);
    gameTimer->setPaused(wasPaused);
    for (int attempt = 0; attempt < 2; ++attempt) {
        game.pressAndReleaseButton(BUTTON_LEFT, pickup);
        game.tick();
        ASSERT_NE(pSpriteObjects[sprite].uObjectDescID, 0);
        EXPECT_EQ(ore_test::nativeItem(pSpriteObjects[sprite].containing_item), ground);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), held);
        EXPECT_EQ(ore_test::ownedItems(*pParty), before);
        EXPECT_EQ(pParty->mm8ArtifactCollection, collection);
        EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    }
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto transferred = ore_test::ownedItems(*pParty);
    EXPECT_EQ(std::ranges::count(transferred[0], held), 1);
    EXPECT_EQ(ore_test::nativeItem(pSpriteObjects[sprite].containing_item), ground);
    game.pressAndReleaseButton(BUTTON_LEFT, pickup);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectPhysicalAcquisition(artifact, collection));
    EXPECT_EQ(pSpriteObjects[sprite].uObjectDescID, 0);
    EXPECT_EQ(std::ranges::count(ore_test::ownedItems(*pParty)[0], held), 1);
    game.pressAndReleaseButton(BUTTON_LEFT, pickup);
    game.tick();
    EXPECT_EQ(ore_test::countItem(*pParty, artifact.itemId), 1);
    EXPECT_EQ(std::ranges::count(ore_test::ownedItems(*pParty)[0], held), 1);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("held_cursor_ground_refusals", 2);
    testing::Test::RecordProperty("actual_portrait_then_ground_transfers", 2);
}
