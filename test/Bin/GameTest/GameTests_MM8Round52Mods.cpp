#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8HorseshoeTestHelpers.h"
#include "MM8MinotaurRecruitTestHelpers.h"
#include "MM8PrivateModsTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8Valkyrie.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace {
constexpr std::array liveFlags = {
    "ENROTH_MM8_MONSTER_LOOT_REROLL", "ENROTH_MM8_CHEST_REROLL", "ENROTH_MM8_ALL_ARTIFACTS", "ENROTH_MM8_STORAGE",
    "ENROTH_MM8_DRAGOON_CLASS", "ENROTH_MM8_ENHANCED_MINOTAUR", "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY",
    "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE", "ENROTH_MM8_PRIVATE_PORTRAITS", "ENROTH_MM8_MOD_DIR",
};

struct Selection {
    const char *name;
    std::array<bool, 9> on = {}; // The first nine of `liveFlags`.
};

class LiveFlags {
 public:
    LiveFlags() {
        for (size_t i = 0; i < liveFlags.size(); ++i)
            if (const char *value = std::getenv(liveFlags[i]))
                _old[i] = value;
    }
    ~LiveFlags() {
        for (size_t i = 0; i < liveFlags.size(); ++i) {
            if (_old[i])
                ::setenv(liveFlags[i], _old[i]->c_str(), 1);
            else
                ::unsetenv(liveFlags[i]);
        }
    }
    void select(const Selection &selection) {
        for (size_t i = 0; i < selection.on.size(); ++i)
            ::setenv(liveFlags[i], selection.on[i] ? "1" : "0", 1);
        ::unsetenv("ENROTH_MM8_MOD_DIR");
    }

 private:
    std::array<std::optional<std::string>, liveFlags.size()> _old;
};

std::vector<Selection> selections() {
    std::vector<Selection> result = {{"none"}};
    constexpr std::array names = {"Fortune's Turn", "chests only", "All Artifacts", "Storage", "Dragoon", "Enhanced Minotaur",
                                  "fresh vendor stock", "horseshoe choice", "custom portraits"};
    for (size_t i = 0; i < names.size(); ++i) {
        Selection alone{names[i]};
        alone.on[i] = true;
        result.push_back(alone);
    }
    Selection all{"all"};
    all.on.fill(true);
    result.push_back(all);
    return result;
}

std::string onOff(bool on) {
    return on ? "On" : "Off";
}

std::string expectedArmorRow() {
    const char *mode = std::getenv("ENROTH_MM8_PRIVATE_ARMOR_EXPECT");
    if (!mode || std::string_view(mode) == "disabled")
        return "Armor AC overrides: Off";
    if (std::string_view(mode) == "loaded")
        return "Armor AC overrides: 1 loaded";
    if (std::string_view(mode) == "ignored")
        return "Armor AC overrides: Native (1 invalid)";
    throw Exception("Unknown isolated armor startup witness mode");
}

std::vector<std::string> expectedRows(const Selection &selection) {
    const auto &[monsters, chests, artifacts, storage, dragoon, minotaur, vendor, horseshoe, portraits] = selection.on;
    return {
        std::string("Fortune's Turn: ") + (monsters ? "On" : chests ? "Chests only" : "Off"),
        "Monster loot: " + onOff(monsters),
        "Chests & other loot: " + onOff(monsters || chests),
        "All Artifacts: " + onOff(artifacts),
        "Item storage: " + onOff(storage),
        std::string("Custom portraits: ") + (portraits ? "Native (no files)" : "Off"),
        expectedArmorRow(),
        "Dragoon class: " + onOff(dragoon),
        "Enhanced Minotaur: " + onOff(minotaur),
        "Custom recruits: None",
        "Fresh vendor stock: " + onOff(vendor),
        "Horseshoe choices: " + onOff(horseshoe),
    };
}

std::vector<std::string> panelRows(const std::vector<DrawnText> &frame) {
    constexpr std::array prefixes = {"Fortune's Turn: ", "Monster loot: ", "Chests & other loot: ", "All Artifacts: ",
        "Item storage: ", "Custom portraits: ", "Armor AC overrides: ", "Dragoon class: ", "Enhanced Minotaur: ",
        "Custom recruits: ", "Fresh vendor stock: ", "Horseshoe choices: "};
    std::vector<std::string> result;
    for (std::string_view prefix : prefixes)
        for (const DrawnText &draw : frame)
            if (draw.text.starts_with(prefix))
                result.push_back(draw.text);
    return result;
}

void openSessionMods(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_SessionMods");
    game.tick(2); // Pause-menu messages are handled after their first draw.
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
}

void closeSessionMods(EngineController &game) {
    game.pressGuiButton("SessionMods_Back");
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

bool hasStorageButton() {
    return std::ranges::any_of(pGUIWindow_CurrentMenu->vButtons, [](const GUIButton *button) { return button->id == "SessionMods_Storage"; });
}

constexpr HouseId adventurersInn = static_cast<HouseId>(185);
constexpr int ravenshoreInnDoor = 209;
constexpr std::string_view minotaurRecruit = "Mixed Minotaur";
constexpr std::string_view dragoonRecruit = "Mixed Dragoon";

int nativeFace(int nativeClassFamily) {
    const auto &classes = engine->_mm8SessionResources->view().portraits.nativeClasses;
    const auto face = std::ranges::find_if(classes, [=](int native) { return native / 2 == nativeClassFamily; });
    if (face == classes.end())
        throw Exception("No native face of class family {}", nativeClassFamily);
    return static_cast<int>(face - classes.begin());
}

std::unique_ptr<MM8SessionResourceBundle> mixedRecruitResources() {
    // The startup resources plus Valkyrie, a native-class Minotaur and a Dragoon from one recruits.json.
    const auto &selected = engine->_mm8SessionResources->view();
    mm8::CustomRecruitRules rules;
    rules.classForms = *selected.classForms;
    rules.enhancedMinotaurDefaultPath = selected.enhancedMinotaurDefaultPath;
    if (selected.appearances)
        rules.appearances = *selected.appearances;
    const int minotaurFace = nativeFace(4);
    const int knightFace = nativeFace(2);
    MemoryFileSystem files("mixed-recruits");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(fmt::format(R"({{"version":1,"game":"mm8","definitions":[
        {{"id":"test.mix:minotaur","version":1,"name":"{}","nativeClass":8,"portrait":{},"voice":{},
          "equipment":"none","level":5}},
        {{"id":"test.mix:dragoon","version":1,"name":"{}","nativeClass":4,
          "classForm":{{"id":"enroth:dragoon","version":1}},"portrait":{},"voice":{},"equipment":"none",
          "stats":[13,13,13,13,13,13,13],
          "skills":[{{"skill":4,"level":1,"mastery":1}},{{"skill":13,"level":1,"mastery":1}},{{"skill":14,"level":1,"mastery":1}}]}}],
        "instances":[{{"id":"test.mix:bull","definition":"test.mix:minotaur","version":1}},
                     {{"id":"test.mix:lancer","definition":"test.mix:dragoon","version":1}}]}})",
        minotaurRecruit, minotaurFace, minotaurFace, dragoonRecruit, knightFace, knightFace)));
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, selected.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = selected.additionalNpcDomains;
    inputs.classForms = selected.classForms;
    inputs.enhancedMinotaurDefaultPath = selected.enhancedMinotaurDefaultPath;
    inputs.appearances = selected.appearances;
    return loadMM8SessionResourceBundle(GameTitle::MM8, inputs, files, rules, mm8::valkyrieRecruit());
}

ItemId firstItem(ItemType type, Skill skill = SKILL_INVALID) {
    for (ItemId id : pItemTable->items.indices()) {
        const auto &item = pItemTable->items[id];
        if (std::to_underlying(id) >= 1 && std::to_underlying(id) <= 802 && item.type == type && (skill == SKILL_INVALID || item.skill == skill))
            return id;
    }
    return ITEM_NULL;
}

ItemId equipped(const Character &member, ItemSlot slot) {
    const auto entry = member.inventory.entry(slot);
    return entry ? entry->itemId : ITEM_NULL;
}

void offerOnBody(EngineController &game, size_t slot, ItemId id) {
    // Declared item fixture on the cursor, then the ordinary paperdoll click.
    game.goToInventory(static_cast<int>(slot));
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    pParty->setHoldingItem(item);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
    game.tick();
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        pParty->takeHoldingItem();
    game.goToGame();
}

void giveHorseshoe(EngineController &game, size_t slot, int points) {
    ASSERT_NO_FATAL_FAILURE(horseshoe_test::grant(pParty));
    ASSERT_NO_FATAL_FAILURE(horseshoe_test::pick(game));
    horseshoe_test::onPortrait(game, static_cast<int>(slot));
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton(fmt::format("Horseshoe_Points{}", points));
    game.tick();
    ASSERT_FALSE(monsterLootPopupOpen());
    ASSERT_NO_FATAL_FAILURE(horseshoe_test::closeInventory(game));
}

Color portraitColor(size_t slot) {
    return private_mm8_test::normalColor(slot);
}

Color drawnPortrait(size_t slot) {
    if (slot >= pParty->pCharacters.size())
        return Color();
    GraphicsImage *image = optionalMM8Portrait(pParty->pCharacters[slot]);
    return image ? image->rgba()[40][29] : Color();
}

void restoreSession(EngineController &game, const Blob &bytes) {
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view());
        GameUI_LoadPlayerPortraitsAndVoices();
        DoPrepareWorld(true, 1);
        mm8::completeSessionRestore();
        completed = true;
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);
}

Blob captureSession(EngineController &game) {
    Blob result;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Mixed party", dates};
        serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &result);
        gameTimer->setPaused(false);
    });
    return result;
}
} // namespace

GAME_TEST(MM8ModSelection, SessionModsShowsEachLaunchChoiceOnlyInItsOwnRows) {
    // Each MM8 mod turned on alone shows only its own rows as on, and Fortune's Turn also turns on chest rerolls.
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    LiveFlags flags;
    MM_AT_SCOPE_EXIT(mm8::mods::setDragoonClassAdopted(false));
    mm8::mods::setDragoonClassAdopted(false);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(true);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (const Selection &selection : selections()) {
        SCOPED_TRACE(selection.name);
        flags.select(selection);
        (void) optionalMM8Portrait(pParty->pCharacters.rosterAt(0)); // The HUD portrait cache reads the switch when drawn.
        ASSERT_NO_FATAL_FAILURE(openSessionMods(game));
        EXPECT_EQ(panelRows(text.back()), expectedRows(selection));
        EXPECT_EQ(hasStorageButton(), selection.on[3]);
        ASSERT_NO_FATAL_FAILURE(closeSessionMods(game));
    }
}

GAME_TEST(MM8ModCombination, MinotaursDragoonsAndCustomRecruitsKeepTheirEquipmentPortraitsAndHorseshoeRewardsTogether) {
    // An enhanced Minotaur hero, a recruits.json Minotaur, a recruits.json Dragoon and Valkyrie share one party. Each
    // keeps its own class equipment rules, portrait art and horseshoe skill points, through a session round trip.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8) || !mm8::mods::dragoonClassEnabled(GameTitle::MM8))
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 and ENROTH_MM8_DRAGOON_CLASS=1 at startup";
    ASSERT_TRUE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath)
        << engine->_mm8SessionResources->enhancedMinotaurRefusalReason().value_or("no refusal was recorded");
    const auto path = *engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath;
    game.goToMainMenu();
    auto previous = std::exchange(engine->_mm8SessionResources, mixedRecruitResources());
    ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    horseshoe_test::Setting choice(nullptr);
    enhanced_minotaur_test::begin(game, std::nullopt);
    enhanced_minotaur_test::finish(game);
    engine->config->debug.NoDamage.setValue(true); // Isolates the door placements from monsters.

    auto members = tapes.custom([] { return static_cast<int>(pParty->pCharacters.size()); });
    auto classes = charTapes.custom([](const Character &member) { return mm8::characterClassIdentity(member); });
    auto helmets = charTapes.custom([](const Character &member) { return equipped(member, ITEM_SLOT_HELMET); });
    auto armor = charTapes.custom([](const Character &member) { return equipped(member, ITEM_SLOT_ARMOUR); });
    auto points = tapes.custom([] {
        std::array<int, 4> result;
        for (size_t slot = 0; slot < result.size(); ++slot)
            result[slot] = slot < pParty->pCharacters.size() ? pParty->pCharacters[slot].uSkillPoints : -1;
        return result;
    });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto shoes = tapes.custom([] { return horseshoe_test::count(*pParty); });
    test.startTaping();

    minotaur_recruit_test::enterInn(game, "out01.odm");
    minotaur_recruit_test::hireAtInn(game, minotaurRecruit);
    minotaur_recruit_test::hireAtInn(game, dragoonRecruit);
    ASSERT_NO_FATAL_FAILURE(minotaur_recruit_test::leaveHouse(game));
    pack_test::enterOutdoorHouse(game, "out02.odm", adventurersInn, ravenshoreInnDoor);
    minotaur_recruit_test::hireAtInn(game, "Valkyrie");
    ASSERT_NO_FATAL_FAILURE(minotaur_recruit_test::leaveHouse(game));
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), pParty->pCharacters.mm8RosterForInstance("test.mix:bull"));
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(2), pParty->pCharacters.mm8RosterForInstance("test.mix:lancer"));
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(3), pParty->pCharacters.mm8RosterForInstance(mm8::valkyrieInstanceId));

    const ItemId helmet = firstItem(ITEM_TYPE_HELMET);
    const ItemId plate = firstItem(ITEM_TYPE_ARMOUR, SKILL_PLATE);
    ASSERT_NE(helmet, ITEM_NULL);
    ASSERT_NE(plate, ITEM_NULL);
    for (size_t slot = 0; slot < 4; ++slot)
        offerOnBody(game, slot, helmet);
    for (size_t slot : {2, 3})
        offerOnBody(game, slot, plate);

    private_mm8_test::Files art(false);
    for (size_t slot = 0; slot < 4; ++slot)
        art.write(*pParty, pParty->pCharacters.rosterIdAt(slot), "normal", portraitColor(slot));
    art.setEnabled(true);

    for (size_t slot = 0; slot < 4; ++slot)
        ASSERT_NO_FATAL_FAILURE(giveHorseshoe(game, slot, static_cast<int>(slot) + 2));

    const auto drawnBefore = std::array{drawnPortrait(0), drawnPortrait(1), drawnPortrait(2), drawnPortrait(3)};
    const Blob saved = captureSession(game);
    ASSERT_FALSE(saved.empty());
    ASSERT_NO_FATAL_FAILURE(restoreSession(game, saved));
    game.tick();
    test.stopTaping();

    const auto minotaur = mm8::enhancedMinotaurClass(path, false);
    const auto dragoon = mm8::dragoonClass(false);
    EXPECT_EQ(members, tape(1, 2, 3, 4));
    EXPECT_EQ(classes.back(), tape(minotaur, minotaur, dragoon, dragoon));
    EXPECT_EQ(helmets.back(), tape(ITEM_NULL, ITEM_NULL, helmet, helmet)); // Minotaurs wear no helmet.
    EXPECT_EQ(armor.back(), tape(ITEM_NULL, ITEM_NULL, ITEM_NULL, plate)); // Only Valkyrie has the Plate skill.
    EXPECT_CONTAINS(held, helmet);
    EXPECT_EQ(held.back(), ITEM_NULL);
    EXPECT_EQ(shoes.back(), 0);
    // The first frame with four members is the party before any horseshoe, since equipping spends no points.
    const auto hired = std::ranges::find_if(points, [](const std::array<int, 4> &frame) { return frame[3] >= 0; });
    ASSERT_NE(hired, points.end());
    for (size_t slot = 0; slot < 4; ++slot)
        EXPECT_EQ(points.back()[slot], (*hired)[slot] + static_cast<int>(slot) + 2) << slot;
    for (size_t slot = 0; slot < 4; ++slot) {
        EXPECT_EQ(drawnBefore[slot], portraitColor(slot)) << slot;
        EXPECT_EQ(drawnPortrait(slot), portraitColor(slot)) << slot; // Art follows the retained identity after the restore.
    }
}
