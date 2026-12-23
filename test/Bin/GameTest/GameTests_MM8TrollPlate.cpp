#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/ItemGrid.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Snapshots/SnapshotSerialization.h"
#include "Utility/ScopeGuard.h"

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

static constexpr ItemId kPlate = static_cast<ItemId>(94);
static constexpr ItemId kChain = static_cast<ItemId>(89);
static constexpr Pointi kDoll(540, 180);
static constexpr uint8_t kPadding = 0x5a;

static void setFixtureEquipment(EngineController &game, int face, ItemId id, Skill skill) {
    Character &hero = pParty->pCharacters[0];
    hero.uCurrentFace = hero.uPrevFace = face;
    hero.uVoiceID = hero.uPrevVoiceID = face;
    hero.SetSexByVoice();
    hero.inventory.clear();
    hero.setSkillValue(skill, CombinedSkillValue::novice());
    Item armor;
    mm8::setItemIdIntoNull(&armor, id, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_EQ(armor.type(), ITEM_TYPE_ARMOUR);
    ASSERT_EQ(armor.skill(), skill);
    armor.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, kPadding);
    ASSERT_TRUE(hero.inventory.tryAdd(Pointi(0, 0), armor));
    game.goToInventory(0);
}

static Pointi armorCell() {
    return characterInventoryGridOrigin(GameTitle::MM8) + Pointi(16, 16);
}

GAME_TEST(MM8TrollPlate, PaperdollRefusesPlateOnBothTrollFaces) {
    // A Knight with a Troll face could wear plate that the Troll paper doll cannot draw.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &fix = engine->config->gameplay.FixMM8TrollPlateArmor;
    const bool originalFix = fix.value();
    ScopeGuard restore([&] { fix.setValue(originalFix); });
    ASSERT_TRUE(fix.value());
    struct Case {
        int face;
        ItemId id;
        Skill skill;
        bool fix;
        bool equips;
    };
    const std::array<Case, 5> cases = {{{22, kPlate, SKILL_PLATE, true, false}, {23, kPlate, SKILL_PLATE, true, false},
        {22, kChain, SKILL_CHAIN, true, true}, {0, kPlate, SKILL_PLATE, true, true}, {23, kPlate, SKILL_PLATE, false, true}}};
    const auto drawn = tapes.drawnTexts();
    for (const auto &[face, id, skill, enabled, equips] : cases) {
        SCOPED_TRACE(face);
        fix.setValue(enabled);
        ASSERT_NO_FATAL_FAILURE(setFixtureEquipment(game, face, id, skill));
        const std::string name = pParty->pCharacters[0].inventory.entry(Pointi(0, 0))->GetDisplayName();
        using ArmorOwners = std::tuple<ItemId, ItemId, ItemId>;
        const auto owners = tapes.custom([id] {
            const auto &inventory = pParty->pCharacters[0].inventory;
            const auto item = inventory.find(id);
            const auto worn = inventory.entry(ITEM_SLOT_ARMOUR);
            return ArmorOwners(item && item.zone() == INVENTORY_ZONE_GRID ? id : ITEM_NULL,
                pParty->pPickedItem.itemId, worn ? worn->itemId : ITEM_NULL);
        });
        const size_t firstFrame = drawn.size();
        test.startTaping();
        game.tick();
        game.pressButton(BUTTON_RIGHT, armorCell());
        game.tick();
        game.releaseButton(BUTTON_RIGHT, armorCell());
        game.tick();
        EXPECT_TRUE(std::any_of(drawn.begin() + firstFrame, drawn.end(), [&](const auto &frame) {
            return frame.contains([&](const DrawnText &line) { return line.text.find(name) != std::string::npos; });
        }));
        EXPECT_EQ(owners, tape(ArmorOwners(id, ITEM_NULL, ITEM_NULL)));
        game.pressAndReleaseButton(BUTTON_LEFT, armorCell());
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, kDoll);
        game.tick();
        test.stopTaping();
        const ArmorOwners packed(id, ITEM_NULL, ITEM_NULL);
        const ArmorOwners held(ITEM_NULL, id, ITEM_NULL);
        if (equips) {
            EXPECT_EQ(owners, tape(packed, held, ArmorOwners(ITEM_NULL, ITEM_NULL, id)));
        } else {
            EXPECT_EQ(owners, tape(packed, held));
            game.pressAndReleaseButton(BUTTON_LEFT, armorCell());
            game.tick();
        }
        game.goToGame();
    }
}

GAME_TEST(MM8TrollPlate, QuickLoadMovesLegacyPlateToItsWearersBackpack) {
    // A save made before the restriction can still have plate on a Troll paper doll.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto &fix = engine->config->gameplay.FixMM8TrollPlateArmor;
    const bool originalFix = fix.value();
    Blob bytes;
    ScopeGuard restore([&] { fix.setValue(originalFix); mm8::testing::setLoadGameOverride({}); });
    fix.setValue(false);
    ASSERT_NO_FATAL_FAILURE(setFixtureEquipment(game, 22, kPlate, SKILL_PLATE));
    game.pressAndReleaseButton(BUTTON_LEFT, armorCell());
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, kDoll);
    game.tick();
    game.goToGame();

    game.runGameRoutine([&] {
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Troll plate", dates};
        const auto &resources = engine->_mm8SessionResources->view();
        serialize(captureMM8FreshSession(source, resources), &bytes);
        mm8::testing::setLoadGameOverride([&bytes](std::string_view slot) {
            mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view(), slot);
            return true;
        });
    });

    using Location = std::tuple<int, ItemSlot, bool, uint8_t, uint8_t>;
    const Location worn(0, ITEM_SLOT_ARMOUR, false, std::to_underlying(ITEM_SLOT_ARMOUR), kPadding);
    const Location packed(0, ITEM_SLOT_INVALID, true, 0, kPadding);
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        const auto armor = charTapes.custom(0, [](const Character &hero) {
            const auto plate = hero.inventory.find(kPlate);
            if (!plate)
                return Location(-1, ITEM_SLOT_INVALID, false, 0, 0);
            return Location(plate.index(), plate.slot(), plate.zone() == INVENTORY_ZONE_GRID,
                plate->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), plate->mm8RawRecord->rawByte(MM8ItemByte::PADDING));
        });
        const auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick();
        ASSERT_EQ(armor, tape(worn));
        game.pressAndReleaseKey(PlatformKey::KEY_F9);
        game.skipLoadingScreen();
        game.tick();
        test.stopTaping();
        ASSERT_EQ(engine->_mm8SessionRestore, nullptr);
        EXPECT_EQ(armor, fixed ? tape(worn, packed) : tape(worn));
        EXPECT_EQ(held, tape(ITEM_NULL));
    }
}
