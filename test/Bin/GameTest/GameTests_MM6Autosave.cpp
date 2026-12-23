#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"
#include "Arcomage/Arcomage.h"
#include "Engine/MM6/MM6ArcomageSection.h"

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/CrashAutosave.h"
#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6ItemEventWrite.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6GeneratedNpcSaveFields.h"
#include "Engine/MM6/MM6GameplayRngSaveFields.h"
#include "Engine/MM6/MM6SessionSave.h"
#include "Engine/MM6/MM6PlainItemProjection.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6PostWorldAdmissionForTest.h"
#include "Engine/MM6/MM6SaveContainer.h"
#include "Engine/MM6/MM6SaveMetadata.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM6HouseServiceData.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Json/Json.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "MM6CampaignChain.h"
#include "ScopedRollForTest.h"

static std::filesystem::path ownerOnlyProfile() {
    const char *value = std::getenv("ENROTH_MM6_RESTART_PROFILE");
    if (!value || !*value)
        return {};
    const std::filesystem::path root = std::filesystem::canonical(std::filesystem::path(value));
    if (root.parent_path() != std::filesystem::canonical(std::filesystem::temp_directory_path()) ||
        !root.filename().string().starts_with("mm6-restart-") ||
        (std::filesystem::status(root).permissions() &
         (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) != std::filesystem::perms::none)
        throw std::runtime_error("MM6 autosave test needs an owner-only system-temp profile");
    return root;
}

static bool arcomageRestartEnabled() {
    const char *flag = std::getenv("ENROTH_MM6_ARCOMAGE_RESTART");
    return flag && std::string_view(flag) == "1";
}

static void expectArcomageRestartState() {
    if (!arcomageRestartEnabled())
        return;
    const Character &wearer = pParty->pCharacters[0];
    EXPECT_EQ(pParty->mm6ArcomageWins, mm6::arcomageChampionshipMask);
    EXPECT_TRUE(pParty->magisterRingClaimed);
    EXPECT_TRUE(wearer.wearsItem(static_cast<ItemId>(299)));
    EXPECT_EQ(wearer.getSkillValue(SKILL_MEDITATION), CombinedSkillValue::none());
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
    EXPECT_EQ(wearer.getSkillValue(SKILL_BODY), CombinedSkillValue::novice(3));
    EXPECT_EQ(wearer.getActualSkillValue(SKILL_BODY), CombinedSkillValue::novice(8));
    EXPECT_EQ(wearer.uSkillPoints, 23);
}

static bool enabled(std::string_view value) {
    const char *flag = std::getenv("ENROTH_MM6_AUTOSAVE_ENABLE");
    return flag && std::string_view(flag) == value;
}

static std::vector<std::uint8_t> fileBytes(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static std::string fileText(const std::filesystem::path &path) {
    std::ifstream input(path);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

static std::string slotSummary(const std::filesystem::path &path) {
    // The EC6 version of a slot and the map it was saved on, or empty while there is no slot.
    if (!std::filesystem::exists(path))
        return {};
    const mm6::SaveContainer container = mm6::decodeSaveContainer(fileBytes(path));
    return fmt::format("v{} {}", container.version, mm6::decodeMetadataSections(container).header.mapFileName);
}

static std::map<std::string, std::string> retainedFiles(const std::filesystem::path &profile) {
    // Files retained in the profile's quarantined-saves folder, by the name and game their notices give.
    std::map<std::string, std::string> result;
    if (!std::filesystem::exists(profile / "quarantined-saves"))
        return result;
    for (const auto &transaction : std::filesystem::directory_iterator(profile / "quarantined-saves")) {
        const Json notice = Json::parse(fileText(transaction.path() / "notice.json"));
        const std::string file = notice.at("file").get<std::string>();
        result.emplace(fmt::format("{} {}", notice.at("game").get<std::string>(), file), fileText(transaction.path() / file));
    }
    return result;
}

static int slotRow(std::string_view fileName) {
    // Row of a slot in the open Save or Load menu, -1 when the menu doesn't list it.
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, fileName, &SavegameSlot::fileName);
    return found == slots.end() ? -1 : static_cast<int>(found - slots.begin());
}

static mm6::SaveHeaderFields crashAutosaveHeader(const std::filesystem::path &profile) {
    // Header of the profile's crash autosave, empty while there is none.
    const std::filesystem::path path = profile / "saves/crashsave.ec6";
    if (!std::filesystem::exists(path))
        return {};
    return mm6::decodeMetadataSections(mm6::decodeSaveContainer(fileBytes(path))).header;
}

static std::map<std::string, std::vector<std::uint8_t>> otherSaveFiles(const std::filesystem::path &profile) {
    // Every file in the profile's saves folder but the crash autosave and its backup, with its bytes.
    std::map<std::string, std::vector<std::uint8_t>> result;
    for (const auto &entry : std::filesystem::directory_iterator(profile / "saves")) {
        const std::string name = entry.path().filename().string();
        if (!name.starts_with("crashsave."))
            result.emplace(name, fileBytes(entry.path()));
    }
    return result;
}

static void crashGame(EngineController &game) {
    // An exception leaves the code that runs the game, the way one leaves the game loop when the game crashes.
    game.runGameRoutine([] {
        EXPECT_THROW(callWithCrashAutosave([] { throw Exception("Test crash"); }), Exception);
    });
}

static void startNewGameThroughInput(EngineController &game, bool minotaurs = false) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    if (minotaurs) {
        for (Pointi arrow : {Pointi(102, 39), Pointi(102, 39), Pointi(261, 39), Pointi(261, 39)}) {
            game.pressAndReleaseButton(BUTTON_LEFT, arrow);
            game.tick();
        }
    }
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        if (minotaurs && minotaur::ready(GameTitle::MM6) && (key == PlatformKey::KEY_DIGIT_1 || key == PlatformKey::KEY_DIGIT_2)) {
            game.pressGuiButton("PartyCreation_Class18");
            game.tick();
        }
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-save-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveFromMenu(EngineController &game) {
    // Saves into the new slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
}

static void confirmTransition(EngineController &game) {
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
}

static void walkOverWestEdge(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-22450, -10000, 100), 180); // Next to the west edge, facing it.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(2); // The party walks off the edge and the travel dialogue opens.
    game.releaseKey(PlatformKey::KEY_UP);
    confirmTransition(game);
}

static void standAtD06Door(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("outd3.odm"), Vec3f(16512, -14550, 100), 90); // South of the d06 door, facing it.
}

static void enterD06(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
}

static void leaveD06(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("d06.blv"), pParty->pos, 0); // Turned around to the way out behind the arrival.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
}

static void killDummy(EngineController &game, Vec3f monsterPos) {
    // The party hits a dummy in front of it until it's dead.
    const Actor *monster = game.spawnMonster(monsterPos, static_cast<MonsterId>(121), SPAWN_DUMMY);
    game.pointMouseAtActor(monster->id);
    for (int attack = 0; attack < 1000 && monster->aiState != Dead; attack++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); frame++)
        game.tick(); // A door opens only for a character who has recovered from the fight.
}

static void loadFromMenu(EngineController &game, int slot) {
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

static std::string partySummary() {
    // Where the party stands, its gold and food, and every character's hit points, spell points and bag.
    std::string result = fmt::format("{} {} {} {} gold {} food {}", pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw,
                                     pParty->GetGold(), pParty->GetFood());
    for (const Character &character : pParty->pCharacters) {
        result += fmt::format(" | hp {} sp {}", character.health, character.mana);
        for (InventoryConstEntry entry : character.inventory.entries())
            result += fmt::format(" {}@{},{}", std::to_underlying(entry->itemId), entry.geometry().x, entry.geometry().y);
    }
    return result;
}

static std::vector<int> deadActors() {
    std::vector<int> result;
    for (const Actor &actor : pActors)
        if (actor.aiState == Dead)
            result.push_back(actor.id);
    return result;
}

static const Vec3f kTavernDoor(-8784, -8690, 300); // A Lonely Knight in New Sorpigal, facing east.
static const Vec3f kGinoSpot(-7896, -5464, 300); // Gino, who wants a bribe from this party, stands to the east.

static void clickOption(EngineController &game, GUIWindow *window, std::string_view label) {
    // Left click in the middle of the shown house or conversation option with this line.
    ASSERT_NE(window, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : window->vButtons)
        if (button->id.contains("Dialogue_Option") && button->rect.h > 0 && button->label == label)
            center = button->rect.center();
    ASSERT_TRUE(center) << "No option " << label;
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

static std::vector<std::string> conversationOptions() {
    // Topics of the street NPC conversation, empty while none is open.
    std::vector<std::string> result;
    if (pDialogueWindow)
        for (GUIButton *button : pDialogueWindow->vButtons)
            if (button->id.starts_with("NpcDialogue_Option"))
                result.push_back(button->label);
    return result;
}

static void pressSpaceAt(EngineController &game, Vec3f position, int viewYaw) {
    // Same map teleport, then Space at the door or the villager in front of the party.
    game.teleportTo(engine->_currentLoadedMapId, position, viewYaw);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

static const Vec3f kTownHallDoor(-11090, -6536, 300); // New Sorpigal Town Hall, facing west.

static void waitUntilTownHallOpens(EngineController &game) {
    // Waits in the rest screen an hour at a time until 10 am, when the Town Hall opens.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    while (pParty->GetPlayingTime().toCivilTime().hour < 10) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick(); // The hour passes.
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static void askJaniceForBounty(EngineController &game) {
    // Janice in the Town Hall answers the Bounty Hunt topic, then the party steps back out, facing east.
    pressSpaceAt(game, kTownHallDoor, 180);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    std::optional<Pointi> portrait;
    for (GUIButton *button : window_SpeakInHouse->vButtons)
        if (button->id.starts_with("House_Npc") && button->label.contains("Janice"))
            portrait = button->rect.center();
    ASSERT_TRUE(portrait);
    game.pressAndReleaseButton(BUTTON_LEFT, *portrait);
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), "Bounty Hunt");
    for (int i = 0; i < 3 && current_screen_type != SCREEN_GAME; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    game.teleportTo(engine->_currentLoadedMapId, kTownHallDoor, 0);
}

static void killBountyMonster(EngineController &game) {
    // The party hits a dummy of this month's New Sorpigal bounty monster in front of it until it's dead.
    Actor *monster = game.spawnMonster(kTownHallDoor + Vec3f(200, 0, 0), pParty->monster_id_for_hunting[HOUSE_FIRST_TOWN_HALL], SPAWN_DUMMY);
    monster->hp = 1; // One hit kills it.
    game.pointMouseAtActor(monster->id);
    for (int attack = 0; attack < 1000 && monster->aiState != Dead; attack++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); frame++)
        game.tick(); // A door opens only for a character who has recovered from the fight.
}

static void loadFromEscapeMenu(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    loadFromMenu(game, slot);
}

static constexpr ItemId kMorgan = static_cast<ItemId>(414); // An artifact amulet.
static constexpr ItemId kAegis = static_cast<ItemId>(423); // A relic shield.
static constexpr ItemId kAcidHalberd = static_cast<ItemId>(38); // Elite Halberd of Acid, special bonus 15.

static void goToHiveSaveSite(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("hive.blv"), Vec3f(-3000, 4182, -1777), 0, -20);
}

static void receiveSaveFixtureItem(EngineController &game, ItemId id, int characterIndex = 0, ItemEnchantment bonus = ITEM_ENCHANTMENT_NULL) {
    game.runGameRoutine([&] {
        Item item = mm6::makeEventItem(17, std::to_underlying(id));
        item.specialEnchantment = bonus;
        item.mm6RawRecord->setWord(12, std::to_underlying(bonus));
        pParty->recordArtifactAcquisition(item);
        pParty->setHoldingItem(item);
    });
    game.pressGuiButton(fmt::format("Game_Character{}", characterIndex + 1));
    game.tick();
}

static constexpr ItemId kOlympianShield = static_cast<ItemId>(83);

static void takeShieldFromHiveChest1(EngineController &game) {
    // With chest luck 0 the hive's chest 1 holds an Olympian Shield of Poison Resistance. The party opens the chest and
    // puts the shield into the second character's backpack.
    mm6::chestTitleState().lcgState = 0;
    game.teleportTo(pMapTable->GetMapInfo("hive.blv"), Vec3f(435, 3707, 1), 90);
    clickMM6CampaignChainIndoorEventFace(game, 41); // Chest 1.
    InventoryEntry entry = vChests[1].inventory.find(kOlympianShield);
    ASSERT_TRUE(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[1].chestTypeId].inventoryOffset + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("Game_Character2");
    game.tick();
}

static constexpr ItemId kPoppysnaps = static_cast<ItemId>(160); // An herb oute3's own data puts on the ground around New Sorpigal.
static constexpr ItemId kCobraEgg = static_cast<ItemId>(474); // Lies on the floor of the Abandoned Temple.
static constexpr ItemId kTempleGong = static_cast<ItemId>(462); // Seven lie on the floor of the Supreme Temple of Baa, the pad byte of their records set.

static void pickUpFromGround(EngineController &game, ItemId item) {
    // The party looks down at the first item of that kind lying on the map and clicks it.
    auto sprite = std::ranges::find_if(pSpriteObjects, [&](const SpriteObject &object) { return object.uObjectDescID && object.containing_item.itemId == item; });
    ASSERT_NE(sprite, pSpriteObjects.end());
    game.teleportTo(engine->_currentLoadedMapId, sprite->vPosition - Vec3f(0, 150, 0), 90, -20);
    game.pointMouseAtSprite(sprite - pSpriteObjects.begin());
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void wearFromBackpack(EngineController &game, int characterIndex, ItemId item) {
    // The character picks the item up in the backpack and drops it on the paperdoll.
    game.goToInventory(characterIndex);
    InventoryEntry entry = pParty->pCharacters[characterIndex].inventory.find(item);
    ASSERT_TRUE(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {520, 150}); // The paperdoll.
    game.tick();
}

static std::string carriedRecords() {
    // Every item the party carries, where it sits and its native record.
    std::string result;
    for (const Character &character : pParty->pCharacters) {
        result += " |";
        for (InventoryConstEntry entry : character.inventory.entries()) {
            const std::string place = entry.zone() == INVENTORY_ZONE_EQUIPMENT ? fmt::format("slot{}", std::to_underlying(entry.slot())) :
                                      fmt::format("{},{}", entry.geometry().x, entry.geometry().y);
            result += fmt::format(" {}@{}:", std::to_underlying(entry->itemId), place);
            if (entry->mm6RawRecord)
                result += fmt::format("{:02x}", fmt::join(*entry->mm6RawRecord, ""));
        }
    }
    return result;
}

static std::string carriedItemName(ItemId itemId) {
    // Identified name of the first such item in the backpacks, or empty.
    for (const Character &character : pParty->pCharacters)
        if (InventoryConstEntry entry = character.inventory.find(itemId))
            return entry->GetIdentifiedName();
    return {};
}

static std::string drawnItems(const AccessibleVector<DrawnQuad> &quads, int characterIndex) {
    // Where the character screen drew the icons of the character's items, in the backpack and on the paperdoll.
    std::set<std::string> icons;
    for (InventoryConstEntry entry : pParty->pCharacters[characterIndex].inventory.entries())
        icons.insert(entry->GetIconName());
    std::string result;
    for (const DrawnQuad &quad : quads)
        if (icons.contains(quad.texture))
            result += fmt::format(" {}@{},{}", quad.texture, quad.position.x, quad.position.y);
    return result;
}

GAME_TEST(MM6AutosaveHeadless, DISABLED_EdgeAndDoorWriteTheAutosave) {
    // MM6 never wrote an autosave, the original writes one for a new party and on every trip to another map.
    if (!enabled("strict-autosave-write"))
        GTEST_SKIP() << "Run only as the first autosave child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path autosave = profile / "saves/autosave.ec6";
    ASSERT_FALSE(std::filesystem::exists(autosave));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    const MapId d06 = pMapTable->GetMapInfo("d06.blv");
    test.startTaping();
    auto mapTape = tapes.map();
    auto autosaveTape = tapes.custom([&] { return slotSummary(autosave); });
    auto backupTape = tapes.custom([&] { return slotSummary(profile / "saves/autosave.ec6.bak"); });

    walkOverWestEdge(game);
    standAtD06Door(game);
    const std::string party = partySummary();
    enterD06(game);

    EXPECT_EQ(mapTape, tape(oute3, outd3, d06));
    EXPECT_EQ(autosaveTape, tape("v5 oute3.odm", "v7 oute3.odm", "v7 outd3.odm")); // A new party on the first map, then each map the party leaves.
    EXPECT_EQ(backupTape, tape("", "v5 oute3.odm", "v7 oute3.odm"));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    std::ofstream(profile / "expected-autosave.txt") << party << "\n";
}

GAME_TEST(MM6AutosaveHeadless, DISABLED_AutosaveLoadsAndQuickSaveComesBack) {
    // MM6 refused quick save and quick load. A fresh process loads the autosave from the d06 door with the party in
    // front of it, and a quick save there comes back with F9 after the party has moved and killed a monster.
    if (!enabled("strict-autosave-reload"))
        GTEST_SKIP() << "Run only after the autosave write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    std::istringstream expected(fileText(profile / "expected-autosave.txt"));
    std::string savedParty;
    ASSERT_TRUE(std::getline(expected, savedParty));
    const std::filesystem::path quickSave = profile / "saves/quicksave0.ec6";
    ASSERT_FALSE(std::filesystem::exists(quickSave));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    test.startTaping();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto partyTape = tapes.custom([] { return partySummary(); });
    auto deadTape = tapes.custom([=] { return engine->_currentLoadedMapId == outd3 ? std::optional(deadActors()) : std::nullopt; });
    auto quickSaveTape = tapes.custom([&] { return slotSummary(quickSave); });

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 1);
    EXPECT_EQ(saveLoadMenu()->slots()[0].header.name, localization->str(LSTR_AUTOSAVE));
    EXPECT_EQ(saveLoadMenu()->slots()[0].header.locationName, "outd3.odm");
    loadFromMenu(game, 0);
    ASSERT_EQ(mapTape.back(), outd3);
    EXPECT_EQ(partyTape.back(), savedParty);

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string quickSavedParty = partyTape.back();
    game.teleportTo(outd3, Vec3f(22000, -10000, 164), 0); // Open ground west of the arrival, facing east.
    killDummy(game, Vec3f(22170, -10000, 164));
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(mapTape, tape(MAP_INVALID, outd3));
    EXPECT_EQ(quickSaveTape, tape("", "v7 outd3.odm"));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    ASSERT_EQ(deadTape.size(), 4);
    EXPECT_EQ(deadTape[1], std::vector<int>());
    EXPECT_EQ(deadTape[2]->size(), 1); // The dummy fell after the quick save.
    EXPECT_EQ(deadTape[3], std::vector<int>()); // And is gone after the quick load.
    EXPECT_EQ(partyTape.back(), quickSavedParty);
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    std::ofstream(profile / "expected-quicksave.txt") << quickSavedParty << "\n";
}

GAME_TEST(MM6AutosaveHeadless, DISABLED_QuickSaveLoadsInFreshProcess) {
    // A fresh MM6 process lists the quick save next to the autosave and loads it with the party where it quick saved.
    if (!enabled("strict-quicksave-reload"))
        GTEST_SKIP() << "Run only after the quick save child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    std::istringstream expected(fileText(profile / "expected-quicksave.txt"));
    std::string savedParty;
    ASSERT_TRUE(std::getline(expected, savedParty));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    test.startTaping();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto partyTape = tapes.custom([] { return partySummary(); });

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 2);
    EXPECT_EQ(saveLoadMenu()->slots()[0].header.name, localization->str(LSTR_AUTOSAVE));
    EXPECT_EQ(saveLoadMenu()->slots()[1].header.name, localization->str(LSTR_QUICKSAVE));
    EXPECT_EQ(saveLoadMenu()->slots()[1].fileName, "quicksave0.ec6");
    loadFromMenu(game, 1);

    EXPECT_EQ(mapTape, tape(MAP_INVALID, outd3));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_EQ(partyTape.back(), savedParty);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6ItemSaveHeadless, DISABLED_ArtifactsSaveWithTheParty) {
    // A party carrying an artifact, a relic or an item with a special bonus couldn't save.
    if (!enabled("strict-item-save-write"))
        GTEST_SKIP() << "Run only as the item save write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path slot = profile / "saves/save000.ec6";
    ASSERT_FALSE(std::filesystem::exists(slot));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    goToHiveSaveSite(game);
    auto statusTape = tapes.statusBar();
    auto quadsTape = tapes.hudQuads();
    auto textTape = tapes.allGUIWindowsText();
    auto shieldTape = charTapes.custom(1, [](const Character &character) {
        InventoryConstEntry entry = character.inventory.entry(ITEM_SLOT_OFF_HAND);
        return entry ? entry->itemId : ITEM_NULL;
    });
    test.startTaping();

    game.tick();
    receiveSaveFixtureItem(game, kMorgan);
    receiveSaveFixtureItem(game, kAegis, 1); // The second character has the Shield skill.
    receiveSaveFixtureItem(game, kAcidHalberd, 1, ITEM_ENCHANTMENT_OF_ACID);
    wearFromBackpack(game, 1, kAegis);
    const std::string items = drawnItems(quadsTape.back(), 1);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    const std::string stats = fmt::format("{}", fmt::join(textTape.back(), "|"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    const std::string records = carriedRecords();
    saveFromMenu(game);

    EXPECT_EQ(shieldTape, tape(ITEM_NULL, kAegis));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_TRUE(std::filesystem::is_regular_file(slot));
    EXPECT_NE(items.find("lshield5"), std::string::npos);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
    std::ofstream(profile / "expected-items.txt") << records << "\n" << items << "\n";
    std::ofstream(profile / "expected-stats.txt") << stats; // The character screen's text has line breaks of its own.
}

GAME_TEST(MM6ItemSaveHeadless, DISABLED_ArtifactsComeBackInFreshProcess) {
    // A fresh MM6 process loads the slot, and the artifact, the relic on the paperdoll and the halberd come back with
    // their native records, drawn where they were and with the same stats on the character screen.
    if (!enabled("strict-item-save-reload"))
        GTEST_SKIP() << "Run only after the item save write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    std::istringstream expected(fileText(profile / "expected-items.txt"));
    std::string savedRecords, savedItems;
    ASSERT_TRUE(std::getline(expected, savedRecords));
    ASSERT_TRUE(std::getline(expected, savedItems));
    const std::string savedStats = fileText(profile / "expected-stats.txt");
    ASSERT_FALSE(savedStats.empty());
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    auto screenTape = tapes.screen();
    auto quadsTape = tapes.hudQuads();
    auto textTape = tapes.allGUIWindowsText();
    auto recordsTape = tapes.custom([] { return carriedRecords(); });
    test.startTaping();

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    game.goToInventory(1);
    const std::string items = drawnItems(quadsTape.back(), 1);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();

    EXPECT_EQ(recordsTape.back(), savedRecords);
    EXPECT_EQ(items, savedItems);
    EXPECT_EQ(fmt::format("{}", fmt::join(textTape.back(), "|")), savedStats);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameLoad, EscapeMenuLoadReplacesTheSession) {
    // MM6 refused Load from the Escape menu. Loading a first-map slot from the map next to a dungeon puts the party back
    // where it saved, and the dungeon it visited after the save is as it was.
    char profileTemplate[] = "mm6-restart-ingame-XXXXXX";
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / profileTemplate).string();
    ASSERT_NE(mkdtemp(created.data()), nullptr);
    const std::filesystem::path profile = std::filesystem::canonical(created);
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    const MapId d06 = pMapTable->GetMapInfo("d06.blv");
    test.startTaping();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto partyTape = tapes.custom([] { return partySummary(); });
    auto d06DeadTape = tapes.custom([=] { return engine->_currentLoadedMapId == d06 ? std::optional(deadActors()) : std::nullopt; });

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    const std::string savedParty = partyTape.back();

    walkOverWestEdge(game);
    standAtD06Door(game);
    enterD06(game);
    const float arrivalYaw = pParty->_viewYaw * std::numbers::pi / 1024;
    killDummy(game, pParty->pos + Vec3f(std::cos(arrivalYaw), std::sin(arrivalYaw), 0) * 150); // In front of the arrival.
    leaveD06(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots()[1].fileName, "save000.ec6");
    loadFromMenu(game, 1);
    ASSERT_EQ(mapTape.back(), oute3);
    const std::string loadedParty = partyTape.back();
    walkOverWestEdge(game);
    standAtD06Door(game);
    enterD06(game);

    EXPECT_EQ(mapTape, tape(oute3, outd3, d06, outd3, oute3, outd3, d06));
    EXPECT_EQ(loadedParty, savedParty);
    ASSERT_EQ(d06DeadTape.size(), 5);
    EXPECT_EQ(d06DeadTape[1], std::vector<int>());
    EXPECT_EQ(d06DeadTape[2]->size(), 1); // The dummy fell.
    EXPECT_EQ(d06DeadTape[4], std::vector<int>()); // The dungeon is as it was before the save.
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithTheCloakOfBaa) {
    // The game couldn't be saved once Wilbur Humphrey had given the Cloak of Baa, an item an MM6 event gives had no
    // record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    pNPCStats->pNPCData[4].dialogue_1_evt_id = 101; // Slicker Silvertongue's refusal gives Wilbur Humphrey this topic.
    auto cloakTape = tapes.hasItem(static_cast<ItemId>(485));
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    enterMM6CampaignChainCastle(game, pMapTable->GetMapInfo("outd3.odm"), 43); // Castle Ironfist.
    talkToMM6CampaignChainNpc(game, 4);
    ASSERT_TRUE(selectMM6CampaignChainTopic(game, 101));
    leaveMM6CampaignChainHouse(game);
    game.pressGuiButton("Game_Character1"); // The cloak comes in hand and goes into the first character's backpack.
    game.tick();
    saveFromMenu(game);

    EXPECT_EQ(cloakTape, tape(false, true));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithDevilPlans) {
    // The game couldn't be saved while the party carried the Devil Plans, the item a monster drops had no record to
    // save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const ItemId plans = static_cast<ItemId>(506);
    game.teleportTo(pMapTable->GetMapInfo("zdwj02.blv"), Vec3f(-128, -300, 1), 90);
    pActors[0].hp = 1; // The Devil Warrior, who carries the plans.
    engine->config->debug.NoDamage.setValue(true); // The other devils of the outpost attack the party.
    auto plansTape = tapes.hasItem(plans);
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    killMM6CampaignChainActor(game, 0);
    for (int frame = 0; frame < 100 && pActors[0].aiState != Removed; frame++)
        game.tick(); // The warrior falls and vanishes, and the plans drop to the floor.
    pickUpMM6CampaignChainFloorItem(game, plans);
    saveFromMenu(game);

    EXPECT_EQ(plansTape, tape(false, true));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithHighClericsKey) {
    // The game couldn't be saved while the party carried the High Cleric's key, the item looted from a monster had no
    // record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const ItemId key = static_cast<ItemId>(567);
    game.teleportTo(pMapTable->GetMapInfo("t7.blv"), Vec3f(2094, -19, 177), 337); // The Temple of Baa's entrance.
    pActors[0].hp = 1; // The priest of Baa who carries the key.
    engine->config->debug.NoDamage.setValue(true); // The temple's priests and acolytes attack the party.
    auto keyTape = tapes.hasItem(key);
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    killMM6CampaignChainActor(game, 0);
    lootMM6CampaignChainCorpse(game, 0);
    saveFromMenu(game);

    EXPECT_EQ(keyTape, tape(false, true));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, StreetNpcBribesAndTavernTipsSurviveLoad) {
    // A load forgot the party's bribes, so the next bribe cost as much as the first, and its tavern drinks and tips, so
    // the barkeep wanted another drink before telling his news again.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto goldTape = tapes.gold();
    auto statusTape = tapes.statusBar();
    auto tipTape = tapes.custom([] { return current_npc_text; });
    auto optionsTape = tapes.custom([] { return conversationOptions(); });
    const std::string tip = localization->str(mm6::houseServiceOptionLabel(mm6::HouseServiceOption::TipBarkeep));
    test.startTaping();

    pressSpaceAt(game, kTavernDoor, 0);
    game.pressGuiButton("House_Npc0"); // The proprietor.
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), localization->str(LSTR_HAVE_A_DRINK));
    clickOption(game, window_SpeakInHouse.get(), tip);
    clickOption(game, window_SpeakInHouse.get(), tip); // MM6's first news row can be silent and leave the cache unset.
    game.pressGuiButton("House_Exit"); // Back to the tavern's residents.
    game.tick();
    game.pressGuiButton("House_Exit");
    game.tick();
    pressSpaceAt(game, kGinoSpot, 0);
    clickOption(game, pDialogueWindow.get(), "Bribe 50 Gold");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    loadFromMenu(game, 1);
    pressSpaceAt(game, kTavernDoor, 0);
    game.pressGuiButton("House_Npc0");
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), tip);
    game.pressGuiButton("House_Exit");
    game.tick();
    game.pressGuiButton("House_Exit");
    game.tick();
    pressSpaceAt(game, kGinoSpot, 0);

    EXPECT_EQ(goldTape, tape(200, 199, 198, 197, 147, 200, 147, 146)); // A drink, two tips, the bribe, the new game, the load and the saved tip.
    EXPECT_MISSES(statusTape, localization->str(LSTR_HAVE_A_DRINK_FIRST));
    ASSERT_EQ(tipTape.size(), 5);
    EXPECT_FALSE(tipTape[1].empty());
    EXPECT_EQ(tipTape, tape(std::string(), tipTape[1], std::string(), tipTape[1], std::string()));
    EXPECT_EQ(optionsTape.back(), (std::vector<std::string>{"Beg", "Threat", "Bribe 100 Gold"}));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, BeaconAndStreetNpcStateSurviveLoad) {
    // A first-map save keeps its beacon together with street-NPC bribes and tavern state.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(mm6::disarmFirstMapManualSave(); mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    Character &caster = pParty->pCharacters[2];
    caster.pActiveSkills[SKILL_WATER] = CombinedSkillValue(10, MASTERY_MASTER);
    caster.bHaveSpell[SPELL_WATER_LLOYDS_BEACON] = true;
    caster.mana = 100;
    auto beaconTape = tapes.custom([] { return pParty->pCharacters[2].vBeacons[0].has_value(); });
    auto slotTape = tapes.custom([&] { return slotSummary(profile / "saves/save000.ec6"); });
    auto goldTape = tapes.gold();
    auto statusTape = tapes.statusBar();
    auto tipTape = tapes.custom([] { return current_npc_text; });
    auto optionsTape = tapes.custom([] { return conversationOptions(); });
    const std::string tip = localization->str(mm6::houseServiceOptionLabel(mm6::HouseServiceOption::TipBarkeep));
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(SPELL_WATER_LLOYDS_BEACON))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(SPELL_WATER_LLOYDS_BEACON)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(SPELL_WATER_LLOYDS_BEACON)));
    game.tick(3); // The spellbook closes, then the cast and the native Beacon book open.
    game.pressGuiButton("LloydsBook_Slot0");
    game.tick(2); // Setting queues the book's close for the next frame.
    for (int frame = 0; caster.timeToRecovery > 0_ticks && frame < 1000; frame++)
        game.tick();

    pressSpaceAt(game, kTavernDoor, 0);
    game.pressGuiButton("House_Npc0"); // The proprietor.
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), localization->str(LSTR_HAVE_A_DRINK));
    clickOption(game, window_SpeakInHouse.get(), tip);
    clickOption(game, window_SpeakInHouse.get(), tip); // MM6's first news row can be silent and leave the cache unset.
    game.pressGuiButton("House_Exit"); // Back to the tavern's residents.
    game.tick();
    game.pressGuiButton("House_Exit");
    game.tick();
    pressSpaceAt(game, kGinoSpot, 0);
    clickOption(game, pDialogueWindow.get(), "Bribe 50 Gold");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    loadFromMenu(game, 1);
    pressSpaceAt(game, kTavernDoor, 0);
    game.pressGuiButton("House_Npc0");
    game.tick();
    clickOption(game, window_SpeakInHouse.get(), tip);
    game.pressGuiButton("House_Exit");
    game.tick();
    game.pressGuiButton("House_Exit");
    game.tick();
    pressSpaceAt(game, kGinoSpot, 0);

    EXPECT_EQ(beaconTape, tape(false, true, false, true));
    EXPECT_EQ(slotTape, tape("", "v5 oute3.odm"));
    EXPECT_EQ(goldTape, tape(200, 199, 198, 197, 147, 200, 147, 146)); // A drink, two tips, the bribe, the new game, the load and the saved tip.
    EXPECT_MISSES(statusTape, localization->str(LSTR_HAVE_A_DRINK_FIRST));
    ASSERT_EQ(tipTape.size(), 5);
    EXPECT_FALSE(tipTape[1].empty());
    EXPECT_EQ(tipTape, tape(std::string(), tipTape[1], std::string(), tipTape[1], std::string()));
    EXPECT_EQ(optionsTape.back(), (std::vector<std::string>{"Beg", "Threat", "Bribe 100 Gold"}));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, HeldItemKeepsGeneratedNpcIdentityAndGameplayRng) {
    // Saving an item held on the cursor discarded generated NPC identities and the gameplay random endpoint.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(mm6::disarmFirstMapManualSave(); mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);

    pressSpaceAt(game, kGinoSpot, 0);
    clickOption(game, pDialogueWindow.get(), "Bribe 50 Gold");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    const auto peasant = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.npcId >= 5000; });
    ASSERT_NE(peasant, pActors.end());
    const int peasantSlot = peasant->id;
    const int generatedId = peasant->npcId;
    auto talkToGenerated = [&] {
        game.teleportTo(engine->_currentLoadedMapId, pActors[peasantSlot].pos - Vec3f(200, 0, 0), 0);
        game.pointMouseAtActor(peasantSlot);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_EQ(speakingNpcId, generatedId);
    };
    talkToGenerated();
    const std::string generatedName = getNPCData(generatedId)->name;
    const auto generatedTopics = conversationOptions();
    ASSERT_FALSE(generatedName.empty());
    ASSERT_FALSE(generatedTopics.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.goToInventory(0);
    InventoryEntry first;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && !first)
            first = entry;
    ASSERT_TRUE(first);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + first.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);

    auto generated = [] {
        return mm6::encodeGeneratedNpcSection(mm6::captureGeneratedNpcFields(pActors, *pNPCStats, "oute3.odm", GameTitle::MM6), GameTitle::MM6);
    };
    const auto savedNpcs = generated();
    const ItemId held = pParty->pPickedItem.itemId;
    saveFromMenu(game);
    ASSERT_EQ(slotSummary(profile / "saves/save000.ec6"), "v7 oute3.odm");
    const auto saved = std::unique_ptr<mm6::SessionSaveFields>(
        new mm6::SessionSaveFields(mm6::decodeSessionSave(fileBytes(profile / "saves/save000.ec6"), GameTitle::MM6)));
    ASSERT_TRUE(saved->resume);
    const auto savedRng = saved->resume->gameplayRng;
    game.goToMainMenu();
    startNewGameThroughInput(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    std::optional<GameplayRandomState> admittedRng;
    std::unique_ptr<mm6::testing::ScopedPostWorldAdmissionForTest> admission;
    MM_AT_SCOPE_EXIT(game.runGameRoutine([&] { admission.reset(); }));
    game.runGameRoutine([&] {
        admission = std::make_unique<mm6::testing::ScopedPostWorldAdmissionForTest>(GameTitle::MM6, [&] {
            admittedRng = mm6::captureGameplayRngFields(*application->component<EngineRandomComponent>(), GameTitle::MM6);
        });
    });
    loadFromMenu(game, 1);
    game.runGameRoutine([&] { admission.reset(); });

    EXPECT_EQ(pParty->pPickedItem.itemId, held);
    EXPECT_EQ(generated(), savedNpcs);
    ASSERT_TRUE(admittedRng);
    EXPECT_EQ(*admittedRng, savedRng);
    EXPECT_EQ(admittedRng->sequentialState, savedRng.sequentialState);
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    talkToGenerated();
    EXPECT_EQ(getNPCData(generatedId)->name, generatedName);
    EXPECT_EQ(conversationOptions(), generatedTopics);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pressSpaceAt(game, kGinoSpot, 0);
    EXPECT_EQ(conversationOptions(), (std::vector<std::string>{"Beg", "Threat", "Bribe 100 Gold"}));
}

GAME_TEST(MM6InGameSave, BountySurvivesLoad) {
    // The game couldn't be saved once Janice in the New Sorpigal Town Hall had named this month's bounty. Loaded after a
    // new game, she names the same monster, and killing it pays.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    waitUntilTownHallOpens(game);
    auto goldTape = tapes.gold();
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto bountyTape = tapes.custom([] { return std::pair(pParty->monster_id_for_hunting[HOUSE_FIRST_TOWN_HALL], pParty->monster_for_hunting_killed[HOUSE_FIRST_TOWN_HALL]); });
    auto countTape = tapes.custom([] { return pParty->uNumBountiesCollected; });
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    askJaniceForBounty(game);
    saveFromMenu(game);
    ASSERT_TRUE(slotTape.back());
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);
    askJaniceForBounty(game);
    killBountyMonster(game);
    askJaniceForBounty(game);

    const MonsterId swordsman = static_cast<MonsterId>(113);
    const std::string name = fmt::format("{::}Expert Swordsman{::}", colorTable.PaleCanary.tag(), colorTable.White.tag());
    const std::string offer = "This month's bounty is on a " + name + ".  Kill it and return before the end of the month to collect the 1700 gold reward.";
    EXPECT_EQ(slotTape, tape(false, true));
    EXPECT_EQ(bountyTape, tape(std::pair(MONSTER_INVALID, false), std::pair(swordsman, false), std::pair(MONSTER_INVALID, false), std::pair(swordsman, false),
                               std::pair(swordsman, true), std::pair(MONSTER_INVALID, false))); // Named, a new game, the load, the kill and the reward.
    EXPECT_EQ(textTape, tape(std::string(), offer, std::string(), offer, std::string(),
                             "Congratulations on defeating the " + name + "!  Here is the 1700 gold reward.  Come back next month for a new bounty.",
                             std::string()));
    EXPECT_EQ(goldTape, tape(200, 1900)); // A level 17 monster.
    EXPECT_EQ(countTape, tape(0, 1));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, BountyKillSurvivesAutosave) {
    // A load forgot the town hall bounties. The autosave written as the party left New Sorpigal with this month's
    // bounty monster dead came back with no bounty, and Janice named a new monster instead of paying. Once she has
    // paid, the game saves.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    waitUntilTownHallOpens(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto bountyTape = tapes.custom([] { return std::pair(pParty->monster_id_for_hunting[HOUSE_FIRST_TOWN_HALL], pParty->monster_for_hunting_killed[HOUSE_FIRST_TOWN_HALL]); });
    auto autosaveTape = tapes.custom([&] { return slotSummary(profile / "saves/autosave.ec6"); });
    auto slotTape = tapes.custom([&] { return slotSummary(profile / "saves/save000.ec6"); });
    test.startTaping();

    askJaniceForBounty(game);
    killBountyMonster(game);
    walkOverWestEdge(game);
    loadFromEscapeMenu(game, 0);
    askJaniceForBounty(game);
    saveFromMenu(game);

    const MonsterId swordsman = static_cast<MonsterId>(113);
    const std::string name = fmt::format("{::}Expert Swordsman{::}", colorTable.PaleCanary.tag(), colorTable.White.tag());
    EXPECT_EQ(mapTape, tape(oute3, outd3, oute3));
    EXPECT_EQ(autosaveTape, tape("v5 oute3.odm", "v7 oute3.odm"));
    EXPECT_EQ(bountyTape, tape(std::pair(MONSTER_INVALID, false), std::pair(swordsman, false), std::pair(swordsman, true), std::pair(MONSTER_INVALID, false)));
    EXPECT_EQ(textTape, tape(std::string(),
                             "This month's bounty is on a " + name + ".  Kill it and return before the end of the month to collect the 1700 gold reward.",
                             std::string(),
                             "Congratulations on defeating the " + name + "!  Here is the 1700 gold reward.  Come back next month for a new bounty.",
                             std::string()));
    EXPECT_EQ(goldTape, tape(200, 1900)); // A level 17 monster.
    EXPECT_EQ(slotTape, tape("", "v7 oute3.odm"));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, CrashAutosaveWritesOnlyItsOwnSlot) {
    // A crash in play saves into the crash autosave, which the Load menu shows. A crash off the game screen, or while
    // the crash autosave is off as it is for tests, saves nothing. No other save changes.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    MM_AT_SCOPE_EXIT(setCrashAutosaveEnabled(false));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto screen = tapes.screen();
    auto crashName = tapes.custom([&] { return crashAutosaveHeader(profile).displayName; });
    auto crashTicks = tapes.custom([&] { return crashAutosaveHeader(profile).playingTicks; });
    auto others = tapes.custom([&] { return otherSaveFiles(profile); });
    auto texts = tapes.drawnTexts();
    test.startTaping();

    crashGame(game);
    game.tick(100); // Five game minutes pass.
    setCrashAutosaveEnabled(true);
    crashGame(game);
    game.tick(100);
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(100); // The character screen closes and five more game minutes pass.
    crashGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);

    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_MENU, SCREEN_LOADGAME));
    EXPECT_EQ(crashName, tape(std::string(), std::string(crashAutosaveStoredTitle)));
    ASSERT_EQ(crashTicks.size(), 3); // None, then the first crash on, then the last one replaced it.
    EXPECT_LT(crashTicks[1], crashTicks[2]);
    EXPECT_EQ(others.size(), 1);
    EXPECT_TRUE(others.front().contains("autosave.ec6")); // The new game's autosave.
    EXPECT_CONTAINS(texts.flatten(), [](const DrawnText &text) { return text.text == crashAutosaveTitle(); });
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithAnArtifactAndARelic) {
    // The game couldn't be saved while the party carried an artifact or a relic, the save took only common items.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    goToHiveSaveSite(game);
    auto morganTape = tapes.hasItem(kMorgan);
    auto aegisTape = tapes.hasItem(kAegis);
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.tick();
    receiveSaveFixtureItem(game, kMorgan);
    receiveSaveFixtureItem(game, kAegis, 1);
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    saveFromMenu(game);

    EXPECT_EQ(morganTape, tape(false, true));
    EXPECT_EQ(aegisTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithASpecialBonus) {
    // The game couldn't be saved while the party carried an item with a special bonus other than Antique.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    goToHiveSaveSite(game);
    auto halberdTape = charTapes.custom(0, [](const Character &character) {
        InventoryConstEntry entry = character.inventory.find(kAcidHalberd);
        return entry ? entry->specialEnchantment : ITEM_ENCHANTMENT_NULL;
    });
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.tick();
    receiveSaveFixtureItem(game, kAcidHalberd, 0, ITEM_ENCHANTMENT_OF_ACID);
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    saveFromMenu(game);

    EXPECT_EQ(halberdTape, tape(ITEM_ENCHANTMENT_NULL, ITEM_ENCHANTMENT_OF_ACID));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithAPoisonResistanceShield) {
    // An item with the Poison Resistance bonus from a chest came out with Earth resistance, which MM6 doesn't have. Worn,
    // the Olympian Shield of Poison Resistance raised no resistance on the stats screen, and the game couldn't be saved.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto shieldTape = charTapes.custom(1, [](const Character &character) {
        InventoryConstEntry entry = character.inventory.entry(ITEM_SLOT_OFF_HAND);
        return entry ? entry->itemId : ITEM_NULL;
    });
    auto textTape = tapes.drawnTexts();
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    takeShieldFromHiveChest1(game);
    wearFromBackpack(game, 1, kOlympianShield); // The second character has the Shield skill.
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    const auto statsScreen = textTape.back();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    saveFromMenu(game);

    auto poisonRow = statsScreen.filter([](const DrawnText &text) { return text.text.starts_with("Poison"); }).map([](const DrawnText &text) { return text.text; });
    EXPECT_EQ(poisonRow, tape(std::string("Poison\f65535\t11023\f00000 / 23\n"))); // The Cleric's 5 and the shield's 18.
    EXPECT_EQ(shieldTape, tape(ITEM_NULL, kOlympianShield));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithAnHerbFromTheGround) {
    // The game couldn't be saved once the party picked up an herb lying near New Sorpigal, before it ever left the
    // first map.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto herbTape = tapes.hasItem(kPoppysnaps);
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    pickUpFromGround(game, kPoppysnaps);
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(herbTape, tape(false, true, false, true)); // Picked up, a new game, the load.
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithAnHerbPickedUpAfterALoad) {
    // The game couldn't be saved once the party picked up an herb that lay near New Sorpigal when the game was saved
    // and loaded.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto herbTape = tapes.hasItem(kPoppysnaps);
    auto slotTape = tapes.custom([&] { return std::pair(std::filesystem::exists(profile / "saves/save000.ec6"),
                                                        std::filesystem::exists(profile / "saves/save001.ec6")); });
    test.startTaping();

    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);
    pickUpFromGround(game, kPoppysnaps);
    saveFromMenu(game);

    EXPECT_EQ(herbTape, tape(false, true));
    EXPECT_EQ(slotTape, tape(std::pair(false, false), std::pair(true, false), std::pair(true, true)));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithACobraEggFromTheFloor) {
    // The game couldn't be saved once the party picked up a Cobra Egg lying in the Abandoned Temple, an item a
    // dungeon's own data puts on the floor had no record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    engine->config->debug.NoActors.setValue(true); // The temple's monsters would come for the party.
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(-24320, -7830, -2201), 90); // In the room with the eggs.
    engine->config->debug.NoActors.setValue(false); // A new game without its monsters can't be saved.
    auto eggTape = tapes.hasItem(kCobraEgg);
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    pickUpFromGround(game, kCobraEgg);
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(eggTape, tape(false, true, false, true)); // Picked up, a new game, the load.
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithRandomGroundTreasure) {
    // The game couldn't be saved once the party picked up random treasure in the Oracle, the generated item had no
    // record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const ItemId belt = static_cast<ItemId>(100);
    mm6::chestTitleState().lcgState = 7; // Chest luck with which the Oracle's third treasure marker rolls a Leather Belt of Speed.
    game.teleportTo(pMapTable->GetMapInfo("oracle.blv"), Vec3f(-1408, 900, -512), 90);
    auto beltTape = tapes.custom([=] { return carriedItemName(belt); });
    auto recordsTape = tapes.custom([] { return carriedRecords(); });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    pickUpFromGround(game, belt);
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(beltTape, tape(std::string(), std::string("Leather Belt of Speed"), std::string(), std::string("Leather Belt of Speed")));
    ASSERT_EQ(recordsTape.size(), 5); // Picked up, the main menu, a new game, the load.
    EXPECT_EQ(recordsTape, tape(recordsTape[0], recordsTape[1], std::string(" | | | |"), recordsTape[3], recordsTape[1]));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithAGiveItemReward) {
    // The game couldn't be saved once the party took the weapon a pile of bones in the Abandoned Temple gives, the item
    // a GiveItem event rolls had no record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    engine->config->debug.NoActors.setValue(true); // The temple's monsters would come for the party.
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(-24320, -7830, -2201), 90);
    engine->config->debug.NoActors.setValue(false); // A new game without its monsters can't be saved.
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId != ITEM_NULL; });
    auto recordsTape = tapes.custom([] { return carriedRecords(); });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    useMM6CampaignChainDecoration(game, 107); // Event 18, a level 1 weapon.
    game.pressGuiButton("Game_Character1"); // The weapon comes in hand and goes into the first character's backpack.
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(heldTape, tape(false, true, false));
    ASSERT_EQ(recordsTape.size(), 5); // In the backpack, the main menu, a new game, the load.
    EXPECT_EQ(recordsTape, tape(recordsTape[0], recordsTape[1], std::string(" | | | |"), recordsTape[3], recordsTape[1]));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithMonsterLoot) {
    // The game couldn't be saved once the party looted a random item from a monster's corpse, the generated item had
    // no record to save.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const ItemId merlin = static_cast<ItemId>(404);
    const Vec3f ahead(std::cos(pParty->_viewYaw * std::numbers::pi / 1024), std::sin(pParty->_viewYaw * std::numbers::pi / 1024), 0);
    Actor *wyrm = game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(39), SPAWN_DUMMY); // A Great Wyrm, whose loot is a level 6 item.
    wyrm->hp = 1;
    const int wyrmId = wyrm->id;
    auto merlinTape = tapes.hasItem(merlin);
    auto recordsTape = tapes.custom([] { return carriedRecords(); });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    mm6::chestTitleState().lcgState = 17; // Chest luck that rolls artifact 404, Merlin.
    for (int frame = 0; frame < 300 && !pActors[wyrmId].IsNotAlive(); frame++) { // Blows can miss.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[wyrmId].aiState != Dead; frame++) // The wyrm falls.
        game.tick();
    game.pointMouseAtActor(wyrmId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(merlinTape, tape(false, true, false, true)); // Looted, a new game, the load.
    ASSERT_EQ(recordsTape.size(), 5);
    EXPECT_EQ(recordsTape, tape(recordsTape[0], recordsTape[1], std::string(" | | | |"), recordsTape[3], recordsTape[1]));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesAfterTheSupremeTempleOfBaa) {
    // The game couldn't be saved once the party had left the Supreme Temple of Baa, the Temple Gongs on its floor came
    // back from the left map without the pad byte of their records.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    const MapId outa3 = pMapTable->GetMapInfo("outa3.odm");
    const MapId t6 = pMapTable->GetMapInfo("t6.blv");
    const auto enterTemple = [&] {
        game.teleportTo(outa3, Vec3f(-19904, -18070, 64), 90); // In front of the temple door on the Hermit's Isle.
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        confirmTransition(game);
    };
    auto mapTape = tapes.map();
    auto gongTape = tapes.custom([=] {
        if (engine->_currentLoadedMapId != t6)
            return std::optional<int>();
        return std::optional<int>(std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
            return object.uObjectDescID && object.containing_item.itemId == kTempleGong;
        }));
    });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    enterTemple();
    game.teleportTo(t6, Vec3f(-2048, 3562, 2048), 90); // In front of the way out.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
    saveFromMenu(game);
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    enterTemple();

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm"), outa3, t6, outa3, t6));
    EXPECT_EQ(gongTape, tape(std::optional<int>(), std::optional<int>(7), std::optional<int>(), std::optional<int>(7)));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, StartingArmorEquippedThroughInputSurvivesSaveAndLoad) {
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    startNewGameThroughInput(game);
    game.goToInventory(0);
    InventoryEntry armor;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
        if (entry->type() == ITEM_TYPE_ARMOUR)
            armor = entry;
    ASSERT_TRUE(armor);
    const ItemId id = armor->itemId;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33) + armor.geometry().topLeft() * 32);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
    game.tick();
    ASSERT_TRUE(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    saveFromMenu(game);
    ASSERT_TRUE(std::filesystem::exists(profile / "saves/save000.ec6"));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    ASSERT_TRUE(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR)->itemId, id);
}

GAME_TEST(MM6Minotaur, DISABLED_TwoSelectableAppearancesSaveAndLoadInFourPersonParty) {
    ASSERT_TRUE(engine->resources()->hasMinotaurArt());
    const std::filesystem::path supplied = ownerOnlyProfile();
    const std::filesystem::path profile = supplied.empty() ? createTempProfile() : supplied;
    MM_AT_SCOPE_EXIT(if (supplied.empty()) std::filesystem::remove_all(profile));
    ASSERT_FALSE(std::filesystem::exists(profile / "saves/save000.ec6"));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    startNewGameThroughInput(game, true);
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    EXPECT_EQ(pParty->pCharacters[0].uCurrentFace, 12);
    EXPECT_EQ(pParty->pCharacters[1].uCurrentFace, 13);
    if (minotaur::ready(GameTitle::MM6)) {
        EXPECT_EQ(pParty->pCharacters[0].classType, static_cast<Class>(18));
        EXPECT_EQ(pParty->pCharacters[1].classType, static_cast<Class>(18));
    }
    EXPECT_EQ(pParty->pCharacters[0].uVoiceID, 0u);
    EXPECT_EQ(pParty->pCharacters[1].uVoiceID, 1u);
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int index = 0; index < 2; ++index) {
        game.goToInventory(index);
        const std::string body = fmt::format("minotaur-fitted/mm8-minotaur/pc{}bod", 21 + index);
        EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const auto &quad) { return quad.texture == body; }));
        game.goToGame();
    }
    // Save an old Cleric-baseline Endurance and an independently developed stat. Loading must retain both,
    // rather than applying the new +2 creation baseline to already stored characters.
    pParty->pCharacters[0]._stats[ATTRIBUTE_ENDURANCE] = 11;
    pParty->pCharacters[1]._stats[ATTRIBUTE_ENDURANCE] = 17;
    if (arcomageRestartEnabled()) {
        game.runGameRoutine([] {
            for (int house = 92; house <= 112; ++house)
                recordArcomageGameResult(static_cast<HouseId>(house), true);
            Character &wearer = pParty->pCharacters[0];
            wearer.setSkillValue(SKILL_MEDITATION, CombinedSkillValue::none());
            wearer.setSkillValue(SKILL_BODY, CombinedSkillValue::novice(3));
            wearer.uSkillPoints = 23;
            Item ring(static_cast<ItemId>(299));
            ring.SetIdentified();
            mm6::ItemRecord28 raw;
            raw.setWord(0, 299);
            raw.setWord(20, 1);
            raw[24] = std::to_underlying(ITEM_SLOT_RING1);
            ring.mm6RawRecord = raw;
            ASSERT_TRUE(wearer.inventory.equip(ITEM_SLOT_RING1, ring));
            pParty->recordArtifactAcquisition(ring);
        });
        expectArcomageRestartState();
    }
    saveFromMenu(game);
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    EXPECT_EQ(pParty->pCharacters[0].uCurrentFace, 12);
    EXPECT_EQ(pParty->pCharacters[1].uCurrentFace, 13);
    if (minotaur::ready(GameTitle::MM6)) {
        EXPECT_EQ(pParty->pCharacters[0].classType, static_cast<Class>(18));
        EXPECT_EQ(pParty->pCharacters[1].classType, static_cast<Class>(18));
    }
    expectArcomageRestartState();
}

GAME_TEST(MM6InGameSave, MixedPotionAndReturnedBottleKeepNativeRecords) {
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    startNewGameThroughInput(game);
    Pointi held, target;
    game.runGameRoutine([&] {
        auto give = [&](int id) {
            mm6::ItemRecord28 raw;
            raw.setWord(0, id);
            raw.setWord(20, std::to_underlying(ITEM_IDENTIFIED));
            raw[26] = 0x5a;
            const auto item = mm6::stagePlainItem(raw, *pItemTable, GameTitle::MM6);
            return pParty->pCharacters[0].inventory.add(item->item).geometry().topLeft();
        };
        held = give(164);
        target = give(165);
    });
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33) + held * 32);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(164));
    game.pressButton(BUTTON_RIGHT, Pointi(30, 33) + target * 32);
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    const InventoryEntry potion = pParty->pCharacters[0].inventory.entry(target);
    ASSERT_EQ(potion->itemId, static_cast<ItemId>(169));
    EXPECT_TRUE(potion->mm6RawRecord);
    if (potion->mm6RawRecord)
        EXPECT_EQ((*potion->mm6RawRecord)[26], 0x5a);
    int bottles = 0;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries(static_cast<ItemId>(163))) {
        EXPECT_TRUE(entry->mm6RawRecord);
        ++bottles;
    }
    ASSERT_EQ(bottles, 1);
    game.goToGame();
    saveFromMenu(game);
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(4);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    EXPECT_EQ(pParty->pCharacters[0].inventory.entry(target)->itemId, static_cast<ItemId>(169));
    EXPECT_EQ((*pParty->pCharacters[0].inventory.entry(target)->mm6RawRecord)[26], 0x5a);
    EXPECT_EQ(std::ranges::distance(pParty->pCharacters[0].inventory.entries(static_cast<ItemId>(163))), 1);
}

GAME_TEST(MM6InGameSave, DISABLED_CopiedOwnerSlotRoundTrip) {
    const std::filesystem::path profile = ownerOnlyProfile();
    ASSERT_FALSE(profile.empty());
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/autosave.ec6"));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    ASSERT_NO_THROW(game.runGameRoutine([] { (void) mm6::readFirstMapManualSlot("autosave.ec6"); }));
    auto inventory = [] {
        std::vector<std::string> result;
        for (const Character &character : pParty->pCharacters) {
            result.push_back(fmt::format("{} {} {}", std::to_underlying(character.classType), character.uCurrentFace,
                character.inventory.size()));
            for (InventoryConstEntry entry : character.inventory.entries()) {
                std::string item = fmt::format("{} {} {} {}", entry.index(), std::to_underlying(entry.zone()),
                    std::to_underlying(entry->itemId), static_cast<std::uint32_t>(entry->flags));
                if (entry->mm6RawRecord)
                    for (std::uint8_t byte : *entry->mm6RawRecord)
                        item += fmt::format(" {:02x}", byte);
                result.push_back(std::move(item));
            }
        }
        return result;
    };
    std::set<std::filesystem::path> existing;
    for (const auto &file : std::filesystem::directory_iterator(profile / "saves"))
        existing.insert(file.path());
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    ASSERT_NE(dynamic_cast<GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get()), nullptr);
    const auto &slots = saveLoadMenu()->slots();
    const auto autosave = std::ranges::find(slots, "autosave.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(autosave, slots.end());
    loadFromMenu(game, autosave - slots.begin());
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(uCurrentlyLoadedLevelType == LEVEL_INDOOR || uCurrentlyLoadedLevelType == LEVEL_OUTDOOR);
    const auto before = inventory();
    const MapId map = engine->_currentLoadedMapId;
    saveFromMenu(game);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    std::filesystem::path created;
    for (const auto &file : std::filesystem::directory_iterator(profile / "saves"))
        if (!existing.contains(file.path()) && file.path().extension() == ".ec6") {
            ASSERT_TRUE(created.empty());
            created = file.path();
        }
    ASSERT_FALSE(created.empty());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    ASSERT_NE(dynamic_cast<GUIWindow_SaveLoad *>(pGUIWindow_CurrentMenu.get()), nullptr);
    const auto &savedSlots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(savedSlots, created.filename().string(), [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, savedSlots.end());
    loadFromMenu(game, saved - savedSlots.begin());
    EXPECT_EQ(engine->_currentLoadedMapId, map);
    EXPECT_EQ(inventory(), before);
}

GAME_TEST(MM6InGameSave, DISABLED_CopiedAutosaveEquipmentContinuation) {
    const std::filesystem::path profile = ownerOnlyProfile();
    ASSERT_FALSE(profile.empty());
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/autosave.ec6"));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    loadFromMenu(game, 0);
    for (int character = 0; character < 4; ++character) {
        game.goToInventory(character);
        std::vector<ItemId> ids;
        for (InventoryEntry entry : pParty->pCharacters[character].inventory.entries())
            if (entry.zone() == INVENTORY_ZONE_GRID && entry->type() >= ITEM_TYPE_SINGLE_HANDED &&
                entry->type() <= ITEM_TYPE_WAND)
                ids.push_back(entry->itemId);
        for (ItemId id : ids) {
            CharacterInventory &inventory = pParty->pCharacters[character].inventory;
            InventoryEntry selected;
            for (InventoryEntry entry : inventory.entries(id))
                if (entry.zone() == INVENTORY_ZONE_GRID)
                    selected = entry;
            if (!selected)
                continue;
            const ItemType type = selected->type();
            const ItemSlot slot = itemSlotsForItemType(type)[0];
            if (inventory.entry(slot))
                continue;
            if (type == ITEM_TYPE_SHIELD) {
                const InventoryEntry main = inventory.entry(ITEM_SLOT_MAIN_HAND);
                if (main && main->type() == ITEM_TYPE_TWO_HANDED)
                    continue;
            }
            game.pressAndReleaseButton(BUTTON_LEFT, Pointi(30, 33) + selected.geometry().topLeft() * 32);
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, id);
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        }
        game.goToGame();
    }
    saveFromMenu(game);
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
}

GAME_TEST(MM6Minotaur, DISABLED_AppearancesSurviveFreshProcessLoadAndResave) {
    ASSERT_TRUE(engine->resources()->hasMinotaurArt());
    const std::filesystem::path profile = ownerOnlyProfile();
    ASSERT_FALSE(profile.empty());
    ASSERT_TRUE(std::filesystem::is_regular_file(profile / "saves/save000.ec6"));
    ASSERT_FALSE(std::filesystem::exists(profile / "saves/save001.ec6"));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    }));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    loadFromMenu(game, saved - slots.begin());
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    EXPECT_EQ(pParty->pCharacters[0]._stats[ATTRIBUTE_ENDURANCE], 11);
    EXPECT_EQ(pParty->pCharacters[1]._stats[ATTRIBUTE_ENDURANCE], 17);
    expectArcomageRestartState();
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int character = 0; character < 2; ++character) {
        EXPECT_EQ(pParty->pCharacters[character].uCurrentFace, 12 + character);
        EXPECT_EQ(pParty->pCharacters[character].uVoiceID, character);
        game.goToInventory(character);
        const std::string body = fmt::format("minotaur-fitted/mm8-minotaur/pc{}bod", 21 + character);
        EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const auto &quad) { return quad.texture == body; }));
        game.goToGame();
    }
    saveFromMenu(game);
    EXPECT_TRUE(std::filesystem::is_regular_file(profile / "saves/save001.ec6"));
}

GAME_TEST(MM6InGameSave, SavesAfterEnchantingAWeapon) {
    // The game couldn't be saved once Master Enchant Item had made a weapon "of Swiftness", a special bonus MM6 lists
    // but never hands out. The highest bonus roll makes it "Antique", the last bonus the spell hands out.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    Character &sorcerer = pParty->pCharacters[2];
    sorcerer.pActiveSkills[skillForSpell(mm6::SPELL_ENCHANT_ITEM)] = CombinedSkillValue(10, MASTERY_MASTER);
    sorcerer.bHaveSpell[mm6::SPELL_ENCHANT_ITEM] = true;
    sorcerer.mana = 100;
    InventoryEntry sword = sorcerer.inventory.add(mm6::makeEventItem(17, 4)); // A Champion Sword as a script gives it, worth 500.
    const Pointi cell = sword.geometry().topLeft();
    auto specialTape = tapes.custom([sword] { return sword->specialEnchantment; });
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(mm6::SPELL_ENCHANT_ITEM))));
    game.tick();
    for (int click = 0; click < 2; click++) { // A second click casts it.
        game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(mm6::SPELL_ENCHANT_ITEM)));
        game.tick();
    }
    game.tick(2); // The book closes, and the item screen opens.
    {
        ScopedRollForTest highestRoll([](int bound) { return bound - 1; });
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
        for (int frame = 0; frame < 100 && (frame == 0 || screenTape.back() != SCREEN_GAME); frame++)
            game.tick(); // The spell lands on the sword, and the screen closes two seconds later.
        EXPECT_TRUE(highestRoll.answered());
    }
    saveFromMenu(game);

    EXPECT_EQ(specialTape, tape(ITEM_ENCHANTMENT_NULL, static_cast<ItemEnchantment>(58)));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, SavesWithTheSwordCastleDarkmoorSummons) {
    // A sword that a Castle Darkmoor panel summons came up as Hades, the last item drawn with its sprite, with no
    // native record, and the game couldn't be saved once the party had picked it up. MM6 summons a Longsword there.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    const MapId cd2 = pMapTable->GetMapInfo("cd2.blv");
    {
        engine->config->debug.NoActors.setValue(true); // The castle's monsters would come for the party.
        MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(false)); // A game without its monsters can't be saved.
        game.teleportTo(cd2, Vec3f(0, 14144, 0), 0, 25); // In front of the panel, looking up at it.
    }
    const ItemId longsword = static_cast<ItemId>(1);
    const ItemId hades = static_cast<ItemId>(415);
    auto longswordTape = tapes.custom([=] {
        int count = pParty->pPickedItem.itemId == longsword;
        for (const Character &character : pParty->pCharacters)
            count += std::ranges::count_if(character.inventory.entries(), [=](InventoryConstEntry entry) { return entry->itemId == longsword; });
        return count;
    });
    auto hadesTape = tapes.hasItem(hades);
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return slotSummary(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.pointMouseAtFace(4269); // Its script summons the sword in front of it.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const auto summoned = std::ranges::find_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID && object.spriteId == static_cast<SpriteId>(1) && (object.vPosition.xy() - Vec2f(317, 14144)).length() < 200;
    });
    ASSERT_NE(summoned, pSpriteObjects.end());
    const int sword = summoned - pSpriteObjects.begin();
    Vec3f lastPosition;
    for (int frame = 0; frame < 100 && pSpriteObjects[sword].vPosition != lastPosition; frame++) {
        lastPosition = pSpriteObjects[sword].vPosition;
        game.tick(); // The sword falls from the panel and comes to rest on the ledge below it.
    }
    ASSERT_EQ(pSpriteObjects[sword].vPosition, lastPosition); // A resting item keeps a small downward velocity.
    const Vec3f below = pSpriteObjects[sword].vPosition;
    game.teleportTo(cd2, Vec3f(below.x, below.y - 150, 1), 90, -20); // On the floor south of the ledge, looking at the sword.
    game.pointMouseAtSprite(sword);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    saveFromMenu(game);

    EXPECT_EQ(longswordTape.delta(), 1);
    EXPECT_EQ(hadesTape, tape(false));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(std::string(), std::string("v7 cd2.blv")));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, UnreadableAutosaveAndQuickSaveAreRetained) {
    // An unreadable autosave or quick save silently blocked later writes to its slot.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    std::filesystem::create_directories(profile / "saves");
    for (const char *name : {"autosave.ec6", "quicksave0.ec6"})
        std::ofstream(profile / "saves" / name) << "not a save";
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    const auto summary = [&](std::string_view name) {
        try {
            return slotSummary(profile / "saves" / name);
        } catch (const std::exception &) {
            return std::string("unreadable");
        }
    };
    auto autosaveTape = tapes.custom([=] { return summary("autosave.ec6"); });
    auto quickSaveTape = tapes.custom([=] { return summary("quicksave0.ec6"); });
    auto keptTape = tapes.custom([&] { return retainedFiles(profile); });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    walkOverWestEdge(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();

    EXPECT_EQ(autosaveTape, tape("v5 oute3.odm", "v7 oute3.odm")); // The new party's autosave, then the one for the trip.
    EXPECT_EQ(quickSaveTape, tape("unreadable", "v7 outd3.odm"));
    using Kept = std::map<std::string, std::string>;
    EXPECT_EQ(keptTape, tape(Kept{{"mm6 autosave.ec6", "not a save"}},
                             Kept{{"mm6 autosave.ec6", "not a save"}, {"mm6 quicksave0.ec6", "not a save"}}));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, QuickSaveReplacesAnOversizedQuickSave) {
    // A quick save file over the size limit refused every later quick save into its slot.
    constexpr std::uintmax_t oversized = 64 * 1024 * 1024 + 1; // One byte over the size limit.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    engine->config->gameplay.QuickSavesCount.setValue(4); // Quick saves go into quicksave0.ec6.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::filesystem::path quickSave = profile / "saves/quicksave0.ec6";
    ASSERT_TRUE(std::filesystem::exists(quickSave));
    std::filesystem::resize_file(quickSave, oversized);
    engine->config->gameplay.QuickSavesCount.setValue(4);
    auto fitsTape = tapes.custom([&] { return std::filesystem::file_size(quickSave) < oversized; });
    auto keptTape = tapes.custom([&] {
        // The retained files by their notices, with their sizes instead of their bytes.
        std::map<std::string, std::uintmax_t> result;
        if (!std::filesystem::exists(profile / "quarantined-saves"))
            return result;
        for (const auto &transaction : std::filesystem::directory_iterator(profile / "quarantined-saves")) {
            const Json notice = Json::parse(fileText(transaction.path() / "notice.json"));
            const std::string file = notice.at("file").get<std::string>();
            result.emplace(fmt::format("{} {}", notice.at("game").get<std::string>(), file), std::filesystem::file_size(transaction.path() / file));
        }
        return result;
    });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();

    EXPECT_EQ(fitsTape, tape(false, true));
    using Kept = std::map<std::string, std::uintmax_t>;
    EXPECT_EQ(keptTape, tape(Kept(), Kept{{"mm6 quicksave0.ec6", oversized}}));
    EXPECT_FALSE(std::filesystem::exists(profile / "saves/quicksave0.ec6.bak"));
    EXPECT_MISSES(statusTape, std::string("This game can't be saved here yet"));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameLoad, LoadMenuLeavesOutADateTooLateForTheCalendar) {
    // Selecting a save whose header held a game time too large to convert read a month name out of bounds.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    saveFromMenu(game);
    saveFromMenu(game);
    mm6::SaveContainer damaged = mm6::decodeSaveContainer(fileBytes(profile / "saves/save000.ec6"));
    mm6::SaveMetadataFields metadata = mm6::decodeMetadataSections(damaged);
    metadata.header.playingTicks = std::int64_t(1) << 62;
    for (const mm6::SaveSection &section : mm6::encodeMetadataSections(metadata))
        *std::ranges::find(damaged.sections, section.tag, &mm6::SaveSection::tag) = section;
    const std::vector<std::uint8_t> damagedBytes = mm6::encodeSaveContainer(damaged);
    std::ofstream(profile / "saves/save000.ec6", std::ios::binary | std::ios::trunc)
        .write(reinterpret_cast<const char *>(damagedBytes.data()), damagedBytes.size());
    auto text = tapes.allGUIWindowsText();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    for (const char *name : {"save000.ec6", "save001.ec6"}) {
        const int row = slotRow(name);
        ASSERT_NE(row, -1);
        game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row));
        game.tick(2);
    }

    std::vector<bool> weekdays; // Whether each frame drew a weekday name, with repeats folded.
    for (const auto &frame : text) {
        const bool drawn = std::ranges::any_of(frame, [](const std::string &line) {
            for (unsigned day = 0; day < 7; day++)
                if (line.contains(localization->dayName(day)))
                    return true;
            return false;
        });
        if (weekdays.empty() || weekdays.back() != drawn)
            weekdays.push_back(drawn);
    }
    EXPECT_EQ(weekdays, std::vector<bool>({false, true}));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameLoad, LoadMenuLoadsASlotFromItsValidBackup) {
    // A slot whose save had gone bad was left out of the Load menu, even with a valid backup next to it.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    saveFromMenu(game);
    const std::string saved = fileText(profile / "saves/save000.ec6");
    std::filesystem::rename(profile / "saves/save000.ec6", profile / "saves/save000.ec6.bak");
    std::ofstream(profile / "saves/save000.ec6") << "not a save";
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    auto mapTape = tapes.map();
    auto filesTape = tapes.custom([&] {
        return std::pair(fileText(profile / "saves/save000.ec6"), fileText(profile / "saves/save000.ec6.bak") == saved);
    });
    test.startTaping();

    walkOverWestEdge(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    const int row = slotRow("save000.ec6");
    ASSERT_NE(row, -1);
    loadFromMenu(game, row);

    EXPECT_EQ(mapTape, tape(oute3, outd3, oute3));
    EXPECT_EQ(filesTape, tape(std::pair(std::string("not a save"), true)));
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, UnreadableBackupDoesNotHideOrBlockItsSlot) {
    // An unreadable backup next to a good save left the slot out of the Load menu and refused every save into it.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    saveFromMenu(game);
    const std::string saved = fileText(profile / "saves/save000.ec6");
    std::ofstream(profile / "saves/save000.ec6.bak") << "not a save";
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    auto mapTape = tapes.map();
    auto backupTape = tapes.custom([&] { return fileText(profile / "saves/save000.ec6.bak") == saved; });
    auto keptTape = tapes.custom([&] { return retainedFiles(profile); });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    walkOverWestEdge(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    const int loadRow = slotRow("save000.ec6");
    ASSERT_NE(loadRow, -1);
    loadFromMenu(game, loadRow);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    const int saveRow = slotRow("save000.ec6");
    ASSERT_NE(saveRow, -1);
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", saveRow));
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.

    EXPECT_EQ(mapTape, tape(oute3, outd3, oute3));
    EXPECT_EQ(backupTape, tape(false, true));
    using Kept = std::map<std::string, std::string>;
    EXPECT_EQ(keptTape, tape(Kept(), Kept{{"mm6 save000.ec6.bak", "not a save"}}));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6InGameSave, FailedAutosaveIsReported) {
    // An autosave that couldn't be written failed without a word, and the player went on as if the trip were saved.
    if (geteuid() == 0)
        GTEST_SKIP() << "Root writes into a read-only folder";
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    std::filesystem::permissions(profile / "saves", std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
    MM_AT_SCOPE_EXIT(std::filesystem::permissions(profile / "saves", std::filesystem::perms::owner_all));
    auto autosaveTape = tapes.custom([&] { return slotSummary(profile / "saves/autosave.ec6"); });
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();

    walkOverWestEdge(game);

    EXPECT_EQ(autosaveTape, tape("v5 oute3.odm"));
    EXPECT_CONTAINS(statusTape, "Save failed, the slot was not changed");
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_error);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

