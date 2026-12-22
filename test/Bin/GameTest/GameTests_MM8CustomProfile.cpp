#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

// These exact disabled tests use an externally created disposable native profile. The manifest must exist before
// engine initialization. No resource-bundle replacement, RAM loader override or late definition publication occurs.
static constexpr std::string_view alphaId = "test.extra:alpha";
static constexpr std::string_view betaId = "test.extra:beta";


static constexpr int64_t customStateExpiry = 1000000000000LL;
static constexpr std::array<int, 3> customKnownSpells = {1, 66, 122};

static MM8CharacterBuffs customBuffFields() {
    MM8CharacterBuffs result;
    for (size_t slot = 0; slot < result.buffs.size(); ++slot) {
        auto &buff = result.buffs[slot];
        // Native slot12 is Regeneration. Dormant metadata cannot heal the later reader's wounded active Alpha.
        buff.expireTimeTicks = slot == 12 ? 0 : customStateExpiry + slot;
        buff.power = 101 + slot;
        buff.mastery = 1 + slot % 4;
        buff.overlayId = slot == 6 ? 0xA155 : 0; // Hammerhands is an opaque WORD, not a physical overlay handle.
    }
    return result;
}

static MM8CharacterUsage customUsageFields() {
    return {{1, 0, 1, 0, 1, 0, 1}, 2, 3};
}

static Color customPreviewColor(int x, int y) {
    return Color((3 + x * 7) % 256, (11 + y * 5) % 256, (x + y) % 256);
}

static RgbaImage customPreviewPixels() {
    auto image = RgbaImage::solid(Color(), Sizei(92, 68));
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            image[y][x] = customPreviewColor(x, y);
    return image;
}

static MM8CharacterBeacons customBeaconFields() {
    const auto map = pMapTable->GetMapInfo("out01.odm");
    const auto nativeMap = engine->_mm8SessionResources->view().beacons.runtimeMap(map).nativeIndex;
    MM8CharacterBeacons result;
    result.beacons[0].unknown = 0xC321; // Nonneutral dormant backing has no preview and is not a present beacon.
    result.beacons[4] = {customStateExpiry + 100, {128, -256, 512}, 37, -21, 0xBEEF, nativeMap};
    return result;
}

static void seedCustomProfileFields() {
    ASSERT_GT(pParty->GetPlayingTime().ticks(), 2);
    ASSERT_LT(pParty->GetPlayingTime().ticks(), customStateExpiry);
    auto &alpha = pParty->pCharacters.rosterAt(50);
    auto &beta = pParty->pCharacters.rosterAt(51);
    ASSERT_EQ(alpha.classType, CLASS_MM8_KNIGHT);
    ASSERT_EQ(beta.classType, CLASS_MM8_CLERIC);
    ASSERT_GE(beta.GetMaxMana(), 7);
    beta.mana = 7;
    alpha.conditions.set(CONDITION_CURSED, Time::fromTicks(1));
    alpha.conditions.set(CONDITION_WEAK, Time::fromTicks(2));
    for (int native : customKnownSpells)
        alpha.setSpellKnown(*mm8::engineSpell(native)); // Declared saved metadata, not learned/cast acquisition.
    applyMM8CharacterBuffs(customBuffFields(), &alpha);
    applyMM8CharacterUsage(customUsageFields(), &alpha);
    MM8CharacterRecord raw;
    replaceMM8CharacterBeacons(customBeaconFields(), &raw);
    MM8BeaconPreviews preview;
    preview.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    preview.characterIdentity = alphaId;
    preview.images[4] = GraphicsImage::Create(customPreviewPixels());
    applyMM8CharacterBeacons(raw, engine->_mm8SessionResources->view().beacons, preview, &alpha);
}

static void assertCustomProfileFields(const Party &party) {
    const auto &alpha = party.pCharacters.rosterAt(50);
    const auto &beta = party.pCharacters.rosterAt(51);
    EXPECT_EQ(alpha.conditions.get(CONDITION_CURSED), Time::fromTicks(1));
    EXPECT_EQ(alpha.conditions.get(CONDITION_WEAK), Time::fromTicks(2));
    for (int native : customKnownSpells)
        EXPECT_TRUE(alpha.knowsSpell(*mm8::engineSpell(native)));
    EXPECT_EQ(captureMM8CharacterBuffs(alpha), customBuffFields());
    EXPECT_EQ(captureMM8CharacterUsage(alpha), customUsageFields());
    EXPECT_EQ(beta.classType, CLASS_MM8_CLERIC);
    EXPECT_EQ(beta.mana, 7);
    MM8CharacterRecord raw;
    MM8BeaconPreviews preview;
    preview.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    preview.characterIdentity = alphaId;
    ASSERT_TRUE(alpha.vBeacons[4]);
    ASSERT_NE(alpha.vBeacons[4]->image, nullptr);
    preview.images[4] = alpha.vBeacons[4]->image;
    captureMM8CharacterBeacons(alpha, raw, engine->_mm8SessionResources->view().beacons, preview, &raw);
    EXPECT_EQ(readMM8CharacterBeacons(raw), customBeaconFields());
    for (int slot = 0; slot < 4; ++slot)
        EXPECT_FALSE(alpha.vBeacons[slot]);
    const auto &image = alpha.vBeacons[4]->image->rgba();
    ASSERT_EQ(image.size(), Sizei(92, 68));
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            EXPECT_EQ(image[y][x], customPreviewColor(x, y));
}

struct CustomProfileOwner {
    std::string instance;
    std::string definition;
    uint32_t version;
    size_t roster;
    bool paid;
    std::string body;
    std::array<std::string, 5> previews;
    bool operator==(const CustomProfileOwner &) const = default;
};

static std::vector<CustomProfileOwner> customProfileOwners(const Party &party, const MM8PartyRecord &native,
                                                          const MM8ExtendedRoster &additional) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<CustomProfileOwner> result;
    for (size_t roster = 0; roster < party.pCharacters.rosterSize(); ++roster) {
        const auto &body = party.pCharacters.rosterAt(roster);
        const auto &binding = party.pCharacters.mm8BindingForRoster(roster);
        auto record = [&] {
            if (roster < 50)
                return native.character(roster);
            const auto row = std::ranges::find(additional.characters, roster, [](const auto &value) { return value.binding.rosterIndex; });
            if (row == additional.characters.end())
                throw Exception("Missing explicit additional owner backing{}", roster);
            return row->body;
        }();
        captureMM8CharacterProgression(body, record, &record);
        captureMM8CharacterFlags(body, record, &record);
        captureMM8CharacterAttributes(body, record, &record);
        captureMM8CharacterConditions(body, record, &record);
        captureMM8CharacterAppearance(body, record, resources.portraits, &record);
        captureMM8CharacterRecovery(body, record, &record);
        captureMM8CharacterResistances(body, record, &record);
        replaceMM8CharacterBuffs(captureMM8CharacterBuffs(body), &record);
        replaceMM8CharacterUsage(captureMM8CharacterUsage(body), &record);
        captureMM8Inventory(body.inventory, record, resources.inventory, &record);
        CustomProfileOwner owner{binding.instanceId, binding.definitionId, binding.definitionVersion, binding.rosterIndex,
            party.pCharacters.mm8FirstHirePaid(roster), {}, {}};
        MM8BeaconPreviews preview;
        preview.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        preview.characterIdentity = binding.instanceId;
        for (int slot = 0; slot < 5; ++slot) {
            if (!body.vBeacons[slot])
                continue;
            preview.images[slot] = body.vBeacons[slot]->image;
            if (!preview.images[slot])
                throw Exception("Present retained beacon lost its decoded image");
            for (Color pixel : preview.images[slot]->rgba().pixels()) {
                owner.previews[slot] += static_cast<char>(pixel.r);
                owner.previews[slot] += static_cast<char>(pixel.g);
                owner.previews[slot] += static_cast<char>(pixel.b);
            }
        }
        captureMM8CharacterBeacons(body, record, resources.beacons, preview, &record);
        // Exclude only live portrait/talk animation from the canonical retained-body comparison.
        owner.body.assign(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        result.push_back(std::move(owner));
    }
    return result;
}

static std::vector<size_t> customProfileOrder() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

static std::vector<int> customProfileQuests() {
    std::vector<int> result;
    for (int id = 1; id <= 512; ++id)
        result.push_back(pParty->_questBits[static_cast<QuestBit>(id)]);
    return result;
}

static std::string customProfileHeld() {
    const auto raw = captureMM8WorldItem(pParty->pPickedItem, engine->_mm8SessionResources->view().inventory);
    return std::string(reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size());
}

static void createCustomProfileHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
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
    game.pressGuiButton("PartyCreation_Skill1");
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
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void finishCustomProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
        game.tick();
    }
    throw Exception("Custom MM8 profile did not reach settled loaded input");
}

static void loadCustomProfile(EngineController &game, std::string_view name) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishCustomProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

static void saveCustomProfile(EngineController &game, bool firstSave) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!firstSave)
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    if (firstSave) {
        game.tick(3);
        for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_U, PlatformKey::KEY_S, PlatformKey::KEY_T}) {
            game.pressAndReleaseKey(key);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}


static void selectCustomProfileMember(EngineController &game, size_t roster) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    if (!pParty->hasActiveCharacter() || pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()) != roster) {
        game.pressGuiButton(fmt::format("Game_Character{}", *slot + 1));
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
}

static void earnCustomProfileReceipts(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                      const MM8PartyRecord &native, const MM8ExtendedRoster &additional) {
    const auto *catalog = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_NE(catalog, nullptr);
    const auto alpha = catalog->findDefinition("test.extra:knight");
    const auto beta = catalog->findDefinition("test.extra:cleric");
    ASSERT_TRUE(alpha);
    ASSERT_TRUE(beta);
    ASSERT_GT(alpha->hireCost, 0);
    ASSERT_GT(beta->hireCost, 0);
    ASSERT_TRUE(beta->requiredQuestBit);
    if (alpha->requiredQuestBit)
        pParty->_questBits.set(static_cast<QuestBit>(*alpha->requiredQuestBit));
    pParty->_questBits.set(static_cast<QuestBit>(*beta->requiredQuestBit)); // Declared original provider prerequisite.
    pParty->SetGold(4321 + alpha->hireCost + beta->hireCost);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    auto owners = tapes.custom([native, additional] { return customProfileOwners(*pParty, native, additional); });
    auto order = tapes.custom(customProfileOrder);
    auto gold = tapes.gold();
    auto quest = tapes.custom(customProfileQuests);
    auto held = tapes.custom(customProfileHeld);
    test.startTaping();
    game.tick();
    auto firstPaid = owners.front();
    firstPaid[50].paid = true;
    auto bothPaid = firstPaid;
    bothPaid[51].paid = true;
    pack_test::selectRetained(game, pParty->pCharacters.rosterAt(50).name);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(customProfileOrder(), (std::vector<size_t>{0, 50}));
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    pack_test::selectRetained(game, pParty->pCharacters.rosterAt(51).name);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(customProfileOrder(), (std::vector<size_t>{0, 50, 51}));
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(51));
    for (size_t roster : {50u, 51u}) {
        selectCustomProfileMember(game, roster);
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
    }
    test.stopTaping();
    EXPECT_EQ(owners, tape(owners.front(), firstPaid, bothPaid));
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 50}, std::vector<size_t>{0, 50, 51},
        std::vector<size_t>{0, 51}, std::vector<size_t>{0}));
    EXPECT_EQ(gold, tape(4321 + alpha->hireCost + beta->hireCost, 4321 + beta->hireCost, 4321));
    EXPECT_EQ(quest, tape(quest.front()));
    EXPECT_EQ(held, tape(held.front()));
    game.goToGame();
    // A settled first-hire receipt bypasses only this definition prerequisite and fee, per availableInnRecruitOffers.
    pParty->_questBits.reset(static_cast<QuestBit>(*beta->requiredQuestBit));
    testing::Test::RecordProperty("actual_custom_first_hires", 2);
    testing::Test::RecordProperty("actual_custom_dismissals", 2);
}

static void assertCustomProfileProvider(bool changedManifest) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto *catalog = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_NE(catalog, nullptr);
    const auto alpha = catalog->findDefinition("test.extra:knight");
    const auto beta = catalog->findDefinition("test.extra:cleric");
    ASSERT_TRUE(alpha);
    ASSERT_TRUE(beta);
    EXPECT_EQ(alpha->identity.definitionVersion, 1u);
    EXPECT_EQ(beta->identity.definitionVersion, 2u);
    if (changedManifest) {
        EXPECT_EQ(alpha->name, "Changed Alpha");
        EXPECT_EQ(beta->name, "Changed Beta");
        EXPECT_EQ(alpha->level, 9);
        EXPECT_EQ(beta->level, 10);
        EXPECT_EQ(catalog->instances().size(), 3u);
        EXPECT_EQ(catalog->instances().front().instanceId, "test.extra:aardvark");
    } else {
        EXPECT_EQ(alpha->name, "Profile Alpha");
        EXPECT_EQ(beta->name, "Profile Beta");
        EXPECT_EQ(catalog->instances().size(), 2u);
    }
}

static void assertCustomProfileState(const Party &party, bool customOnly) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    const auto alpha = party.pCharacters.mm8RosterForInstance(alphaId);
    const auto beta = party.pCharacters.mm8RosterForInstance(betaId);
    ASSERT_TRUE(alpha);
    ASSERT_TRUE(beta);
    EXPECT_EQ(*alpha, 50u);
    EXPECT_EQ(*beta, 51u);
    EXPECT_FALSE(party.pCharacters.mm8RosterForInstance("test.extra:aardvark"));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(*alpha));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(*beta));
    const Character &first = party.pCharacters.rosterAt(*alpha);
    const Character &second = party.pCharacters.rosterAt(*beta);
    EXPECT_EQ(first.name, "Retained Alpha");
    EXPECT_EQ(second.name, "Retained Beta");
    EXPECT_EQ(first.uLevel, 6);
    EXPECT_EQ(second.uLevel, 7);
    EXPECT_EQ(first.health, 17);
    EXPECT_EQ(first.mana, 0);
    EXPECT_EQ(first.experience, 24000);
    EXPECT_EQ(first.uSkillPoints, 37u);
    EXPECT_EQ(first.mm8Biography, "Retained Alpha history survives changed defaults.");
    EXPECT_EQ(static_cast<uint16_t>(first.sResFireBase), 0xC123u);
    EXPECT_EQ(static_cast<uint16_t>(first.sResFireBonus), 0xA123u);
    EXPECT_EQ(first.mm8RosterReceiptBit, 0);
    EXPECT_EQ(second.mm8RosterReceiptBit, 0);
    EXPECT_EQ(party.GetGold(), 4321);
    ASSERT_EQ(first.inventory.size(), 1);
    EXPECT_FALSE(first.inventory.entry(0));
    const Item empty = first.inventory.vacantItem(0);
    ASSERT_TRUE(empty.mm8RawRecord);
    EXPECT_EQ(empty.maxCharges, 17);
    EXPECT_EQ(empty.mm8RawRecord->rawByte(MM8ItemByte::MAX_CHARGES), 17);
    EXPECT_EQ(empty.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    const auto item = first.inventory.entry(2);
    ASSERT_TRUE(item);
    EXPECT_EQ(item->itemId, static_cast<ItemId>(1));
    EXPECT_EQ(item->maxCharges, 17);
    ASSERT_TRUE(item->mm8RawRecord);
    EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    if (customOnly) {
        ASSERT_EQ(party.pCharacters.size(), 2u);
        EXPECT_EQ(party.pCharacters.rosterIdAt(0), *beta);
        EXPECT_EQ(party.pCharacters.rosterIdAt(1), *alpha);
    } else {
        ASSERT_EQ(party.pCharacters.size(), 5u);
        const std::array<size_t, 5> expected = {0, 49, 7, 28, *beta};
        for (size_t slot = 0; slot < expected.size(); ++slot)
            EXPECT_EQ(party.pCharacters.rosterIdAt(slot), expected[slot]);
        EXPECT_FALSE(party.pCharacters.activeIndexForRoster(*alpha));
    }
    assertCustomProfileFields(party);
}

static void assertCustomProfilePacket(std::string_view slot, bool customOnly) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
                                               engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    assertCustomProfileState(candidate->session->party(), customOnly);
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(candidate->session->originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    ASSERT_EQ(extension.characters.size(), 2u);
    const auto alpha = std::ranges::find(extension.characters, alphaId, [](const auto &row) { return row.binding.instanceId; });
    ASSERT_NE(alpha, extension.characters.end());
    EXPECT_TRUE(alpha->firstHirePaid);
    EXPECT_EQ(alpha->body.rawItem(0).rawByte(MM8ItemByte::MAX_CHARGES), 17);
    EXPECT_EQ(alpha->body.rawItem(0).rawByte(MM8ItemByte::PADDING), 0xA5);
    EXPECT_EQ(alpha->body.rawItem(2).rawDword(MM8ItemDword::NUMBER), 1);
    EXPECT_EQ(alpha->body.conditionTicks(0), 1);
    EXPECT_EQ(alpha->body.conditionTicks(1), 2);
    for (int id : customKnownSpells)
        EXPECT_TRUE(alpha->body.knowsSpell(*mm8::engineSpell(id)));
    EXPECT_EQ(readMM8CharacterBuffs(alpha->body), customBuffFields());
    EXPECT_EQ(readMM8CharacterUsage(alpha->body), customUsageFields());
    EXPECT_EQ(readMM8CharacterBeacons(alpha->body), customBeaconFields());
    EXPECT_EQ(alpha->beaconRgb[4].size(), 92u * 68 * 3);
    for (int slot = 0; slot < 4; ++slot)
        EXPECT_TRUE(alpha->beaconRgb[slot].empty());
    size_t pixel = 0;
    for (int y = 0; y < 68; ++y)
        for (int x = 0; x < 92; ++x) {
            const Color expected = customPreviewColor(x, y);
            ASSERT_LT(pixel + 2, alpha->beaconRgb[4].size());
            EXPECT_EQ(alpha->beaconRgb[4][pixel++], expected.r);
            EXPECT_EQ(alpha->beaconRgb[4][pixel++], expected.g);
            EXPECT_EQ(alpha->beaconRgb[4][pixel++], expected.b);
        }
    const MM8PartyRecord native(candidate->session->originalPacket().read("party.bin"));
    EXPECT_EQ(customProfileOwners(candidate->session->party(), native, extension), customProfileOwners(*pParty, native, extension));
}


static void customProfileRefill(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                const MM8PartyRecord &native, const MM8ExtendedRoster &additional) {
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Protection during actual-door placement, not combat acceptance.
    ASSERT_EQ(customProfileOrder(), (std::vector<size_t>{0, 49, 7, 28}));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(50));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(51));
    ASSERT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    ASSERT_TRUE(pParty->pCharacters.mm8FirstHirePaid(51));
    ASSERT_EQ(pParty->GetGold(), 4321);
    auto owners = tapes.custom([native, additional] { return customProfileOwners(*pParty, native, additional); });
    auto order = tapes.custom(customProfileOrder);
    auto gold = tapes.gold();
    auto quest = tapes.custom(customProfileQuests);
    auto held = tapes.custom(customProfileHeld);
    const auto island = pMapTable->GetMapInfo("out01.odm");
    const auto temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_GT(pOutdoor->ddm.lastRespawnDay, 0);
    const int before = pOutdoor->ddm.respawnCount;
    auto maps = tapes.map();
    auto generations = tapes.custom([island] { return engine->_currentLoadedMapId == island ? pOutdoor->ddm.respawnCount : -1; });
    auto clock = tapes.time();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple));
    {
        // Declared return eligibility. The original exit and native loader perform the observed refill.
        ScopedRollback interval(&pMapTable->pInfos[island].respawnIntervalDays, 0u);
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
    }
    test.stopTaping();
    EXPECT_EQ(owners, tape(owners.front()));
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 49, 7, 28}));
    EXPECT_EQ(gold, tape(4321));
    EXPECT_EQ(quest, tape(quest.front()));
    EXPECT_EQ(held, tape(held.front()));
    EXPECT_EQ(maps, tape(island, temple, island));
    EXPECT_EQ(generations, tape(before, -1, before + 1));
    EXPECT_TRUE(std::is_sorted(clock.begin(), clock.end()));
    EXPECT_LT(clock.back() - clock.front(), Duration::fromMinutes(1));
    assertCustomProfileFields(*pParty);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    const auto beta = engine->_mm8SessionResources->view().customRecruits->findDefinition("test.extra:cleric");
    ASSERT_TRUE(beta);
    ASSERT_TRUE(beta->requiredQuestBit);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(*beta->requiredQuestBit)]);
    auto rehireOwners = tapes.custom([native, additional] { return customProfileOwners(*pParty, native, additional); });
    auto rehireOrder = tapes.custom(customProfileOrder);
    auto rehireGold = tapes.gold();
    auto rehireQuest = tapes.custom(customProfileQuests);
    test.startTaping();
    game.tick();
    pack_test::selectRetained(game, pParty->pCharacters.rosterAt(51).name);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    test.stopTaping();
    EXPECT_EQ(rehireOwners, tape(rehireOwners.front()));
    EXPECT_EQ(rehireOrder, tape(std::vector<size_t>{0, 49, 7, 28}, std::vector<size_t>{0, 49, 7, 28, 51}));
    EXPECT_EQ(rehireGold, tape(4321));
    EXPECT_EQ(rehireQuest, tape(rehireQuest.front()));
    game.goToGame();
    selectCustomProfileMember(game, 51); // Preserve the original writer's selected fifth and reader timing.
    testing::Test::RecordProperty("inactive_custom_timed_refills", 1);
    testing::Test::RecordProperty("canonical_retained_custom_refill_owners", 52);
    testing::Test::RecordProperty("custom_paid_rehire_after_quest_and_refill", 1);
}

static constexpr std::string_view versionAlphaId = "test.version:alpha";
static constexpr std::string_view versionKnightId = "test.version:knight";

static void assertRecruitVersionProvider(uint32_t version, const std::vector<uint32_t> &compatible) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(ufs->exists(mm8::customRecruitManifestPath));
    const auto *catalog = engine->_mm8SessionResources->view().customRecruits;
    ASSERT_NE(catalog, nullptr);
    ASSERT_EQ(catalog->instances().size(), 1u);
    EXPECT_EQ(catalog->instances().front().instanceId, versionAlphaId);
    const auto knight = catalog->findDefinition(versionKnightId);
    ASSERT_TRUE(knight);
    EXPECT_EQ(knight->identity.definitionVersion, version);
    EXPECT_EQ(knight->compatibleVersions, compatible);
    EXPECT_EQ(knight->name, version == 1 ? "First Knight" : version == 2 ? "Second Knight" : "Third Knight");
}

static std::pair<uint32_t, uint32_t> savedRecruitVersions(std::string_view file) {
    // The file's own bytes, before staging moves a compatible version to the current one.
    MM8SaveEnvelope packet;
    deserialize(ufs->read(fmt::format("saves/{}", file)), &packet);
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(packet.read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    MM8ForkState fork;
    decodeMM8ForkState(packet.read(MM8_FORK_STATE_ENTRY), GameTitle::MM8, &fork);
    const auto row = std::ranges::find(extension.characters, versionAlphaId, [](const auto &value) { return value.binding.instanceId; });
    const auto traits = std::ranges::find(fork.characters, versionAlphaId, &MM8ForkCharacterState::instanceId);
    if (row == extension.characters.end() || traits == fork.characters.end())
        throw Exception("Save '{}' has no '{}'", file, versionAlphaId);
    return {row->binding.definitionVersion, traits->definitionVersion};
}

static void assertVersionRecruitInParty(uint32_t version) {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 51u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(versionAlphaId), std::optional<size_t>(50));
    const auto &binding = pParty->pCharacters.mm8BindingForRoster(50);
    EXPECT_EQ(binding.definitionId, versionKnightId);
    EXPECT_EQ(binding.definitionVersion, version);
    EXPECT_EQ(customProfileOrder(), (std::vector<size_t>{0, 50}));
    const Character &knight = pParty->pCharacters.rosterAt(50);
    EXPECT_EQ(knight.name, "First Knight");
    EXPECT_EQ(knight.uLevel, 2);
    EXPECT_EQ(knight.classType, CLASS_MM8_KNIGHT);
}

static constexpr std::string_view formAlphaId = "test.version:formalpha";
static constexpr std::string_view versionFormId = "test.version:form";

static void assertClassVersionProvider(uint32_t version, const std::vector<uint32_t> &compatible) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_TRUE(ufs->exists("mods/mm8/classes.json"));
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_NE(resources.classForms, nullptr);
    const auto *form = resources.classForms->findRegistered(versionFormId);
    ASSERT_NE(form, nullptr);
    EXPECT_EQ(form->identity, (mm8::ClassFormIdentity{4, mm8::ClassFormRef{std::string(versionFormId), version}}));
    EXPECT_EQ(form->compatibleVersions, compatible);
    EXPECT_EQ(form->rules.name, version == 1 ? "First Form" : version == 2 ? "Second Form" : "Third Form");
    ASSERT_NE(resources.customRecruits, nullptr);
    ASSERT_EQ(resources.customRecruits->instances().size(), 1u);
    EXPECT_EQ(resources.customRecruits->instances().front().instanceId, formAlphaId);
    const auto knight = resources.customRecruits->findDefinition("test.version:formknight");
    ASSERT_TRUE(knight);
    EXPECT_EQ(knight->identity.definitionVersion, 1u);
    EXPECT_EQ(knight->classForm, form->identity.form);
}

static MM8SaveEnvelope profileSavePacket(std::string_view file) {
    MM8SaveEnvelope packet;
    deserialize(ufs->read(fmt::format("saves/{}", file)), &packet);
    return packet;
}

static uint32_t savedClassFormVersion(std::string_view file) {
    // The file's own bytes, before staging moves a compatible version to the loaded one.
    MM8ClassFormState state;
    decodeMM8ClassFormState(profileSavePacket(file).read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &state);
    const auto row = std::ranges::find(state.characters, formAlphaId, &MM8ClassFormBinding::instanceId);
    if (row == state.characters.end() || !row->form || row->form->id != versionFormId)
        throw Exception("Save '{}' has no '{}' form for '{}'", file, versionFormId, formAlphaId);
    return row->form->version;
}

static void assertFormRecruitInParty(uint32_t version) {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 51u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(formAlphaId), std::optional<size_t>(50));
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(50).definitionVersion, 1u);
    EXPECT_EQ(customProfileOrder(), (std::vector<size_t>{0, 50}));
    const Character &knight = pParty->pCharacters.rosterAt(50);
    EXPECT_EQ(knight.name, "Form Knight");
    EXPECT_EQ(knight.uLevel, 2);
    EXPECT_EQ(knight.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(mm8::characterClassIdentity(knight), (mm8::ClassFormIdentity{4, mm8::ClassFormRef{std::string(versionFormId), version}}));
}

GAME_TEST(MM8CustomProfile, DISABLED_WriteProfile) {
    assertCustomProfileProvider(false);
    createCustomProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
    const auto initial = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8",
                                             engine->_mm8SessionResources->view());
    ASSERT_TRUE(initial);
    ASSERT_EQ(initial->session->party().pCharacters.rosterSize(), 52u);
    EXPECT_FALSE(initial->session->party().pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(initial->session->party().pCharacters.mm8FirstHirePaid(51));
    const MM8PartyRecord native(initial->session->originalPacket().read("party.bin"));
    MM8ExtendedRoster additional;
    decodeMM8ExtendedRoster(initial->session->originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &additional);
    earnCustomProfileReceipts(game, test, tapes, native, additional);
    // Declared retained progression and field fixtures follow the actual paid hire/dismiss transactions.
    auto &alpha = pParty->pCharacters.rosterAt(50);
    auto &beta = pParty->pCharacters.rosterAt(51);
    alpha.name = "Retained Alpha";
    beta.name = "Retained Beta";
    alpha.uLevel = 6;
    beta.uLevel = 7;
    alpha.health = 17;
    alpha.mana = 0;
    alpha.experience = 24000;
    alpha.uSkillPoints = 37;
    alpha.mm8Biography = "Retained Alpha history survives changed defaults.";
    alpha.sResFireBase = static_cast<int16_t>(0xC123);
    alpha.sResFireBonus = static_cast<int16_t>(0xA123);
    auto item = mm8::addItemById(&alpha.inventory, static_cast<ItemId>(1));
    ASSERT_TRUE(item);
    ASSERT_EQ(item.index(), 0);
    ASSERT_TRUE(item->mm8RawRecord);
    item->maxCharges = 17;
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xA5);
    const Item moved = alpha.inventory.take(item);
    const auto &definition = engine->_mm8SessionResources->view().inventory.definition(moved.itemId);
    ASSERT_TRUE(alpha.inventory.tryRestoreAt(2, Pointi(0, 0), moved, {moved.itemId, definition.footprint}));
    seedCustomProfileFields();
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 4>{0, 49, 7, 28});
        pParty->setActiveCharacterIndex(0);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    customProfileRefill(game, test, tapes, native, additional);
    EXPECT_EQ(pParty->GetGold(), 4321);
    assertCustomProfileState(*pParty, false);
    saveCustomProfile(game, true);
    assertCustomProfilePacket("save000.mm8", false);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    assertCustomProfilePacket("quicksave0.mm8", false);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishCustomProfileLoad(game);
    assertCustomProfileState(*pParty, false);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
}

static void inspectRetainedCustomProfile(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                        const char *captureStem = nullptr) {
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    assertCustomProfileState(*pParty, false);
    const auto *inn = window_SpeakInHouse.get();
    const int selected = pParty->activeCharacterIndex();
    const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == "Retained Alpha";
    });
    ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
    const auto id = (*offer)->id;
    game.pressGuiButton(id);
    game.tick();
    game.pressGuiButton("MM8Inn_Inspect");
    game.tick();
    auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    ASSERT_NE(record, nullptr);
    ASSERT_NE(record->displayedCharacter(), nullptr);
    EXPECT_NE(record->displayedCharacter(), &pParty->pCharacters.rosterAt(50));
    EXPECT_EQ(record->displayedCharacter()->name, "Retained Alpha");
    EXPECT_EQ(record->displayedCharacter()->uLevel, 6);
    EXPECT_EQ(record->displayedCharacter()->health, 17);
    EXPECT_EQ(record->displayedCharacter()->uSkillPoints, 37u);
    EXPECT_EQ(record->displayedCharacter()->mm8Biography, "Retained Alpha history survives changed defaults.");
    EXPECT_EQ(record->displayedCharacterId(), 50);
    const auto capture = [&](const char *name) {
        if (!captureStem)
            return;
        const auto path = fmt::format("{}-{}.png", captureStem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("stats");
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    const auto item = record->displayedCharacter()->inventory.entry(2);
    ASSERT_TRUE(item);
    ASSERT_TRUE(item->mm8RawRecord);
    EXPECT_EQ(item->maxCharges, 17);
    EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0xA5);
    game.pressAndReleaseButton(BUTTON_LEFT, {16, 40});
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    capture("inventory");
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.pressGuiButton("MM8Inspect_Biography");
    game.tick();
    std::string biography;
    for (const auto &line : texts.back())
        if (line.position.x == 16 && line.position.y >= 64 && line.position.y < 326) {
            if (!biography.empty())
                biography += ' ';
            biography += line.text;
        }
    EXPECT_EQ(biography, "Retained Alpha history survives changed defaults.");
    capture("biography");
    game.pressGuiButton("MM8Inspect_Spells");
    game.tick();
    capture("spells");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(window_SpeakInHouse.get(), inn);
    EXPECT_EQ(pParty->activeCharacterIndex(), selected);
    assertCustomProfileState(*pParty, false);
    game.goToGame();
}

GAME_TEST(MM8CustomProfile, DISABLED_CaptureRetainedInspection) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_RELOADED_INSPECTION_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    inspectRetainedCustomProfile(game, test, tapes, stem);
    assertCustomProfilePacket("save000.mm8", false);
}

GAME_TEST(MM8CustomProfile, DISABLED_ReloadProfile) {
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    assertCustomProfileState(*pParty, false);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    inspectRetainedCustomProfile(game, test, tapes);
    // Explicit custom-only occupied-order fixture, preserving the same two retained bodies and all native records.
    game.runGameRoutine([&] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{51, 50});
        pParty->setActiveCharacterIndex(1);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    saveCustomProfile(game, false);
    assertCustomProfilePacket("save000.mm8", true);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave1.mm8"));
    assertCustomProfilePacket("quicksave1.mm8", true);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    finishCustomProfileLoad(game);
    assertCustomProfileState(*pParty, true);
}

GAME_TEST(MM8CustomProfile, DISABLED_VerifyRetainedProfile) {
    assertCustomProfileProvider(true);
    loadCustomProfile(game, "save000.mm8");
    assertCustomProfileState(*pParty, true);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    MM8ExtendedRoster extension;
    decodeMM8ExtendedRoster(retained->read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extension);
    EXPECT_EQ(extension.occupiedInstanceIds, (std::vector<std::string>{std::string(betaId), std::string(alphaId)}));
    assertCustomProfilePacket("save000.mm8", true);
    assertCustomProfilePacket("quicksave1.mm8", true);
}

GAME_TEST(MM8CustomProfile, DISABLED_RefuseRemovedManifest) {
    // Saving over a slot whose save needed the removed recruits.json was refused as "MM8 save could not be confirmed.",
    // as if the file were broken.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    std::vector<std::pair<std::string, std::string>> files;
    for (const auto &entry : ufs->ls("saves"))
        files.emplace_back(entry.name, std::string(ufs->read(fmt::format("saves/{}", entry.name)).str()));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    for (std::string_view slot : {"autosave.mm8", "quicksave0.mm8", "quicksave1.mm8", "save000.mm8"}) {
        EXPECT_EQ(loadMenuRefusal(slot), profileSlotRefusal(slot)) << slot;
        EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot, engine->_mm8SessionResources->view()),
            mm8::SessionCompatibilityError) << slot;
    }
    game.goToMainMenu();
    createCustomProfileHero(game); // The new party's autosave meets the retained custom autosave.
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Protection during actual-door placement, not combat acceptance.
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    auto status = tapes.statusBar();
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple)); // The departure autosave meets it again.
    test.stopTaping();
    EXPECT_EQ(maps, tape(island, temple));
    EXPECT_CONTAINS(status, std::string(mm8::incompatibleSlotSaveRefusal));
    EXPECT_MISSES(status, std::string("MM8 save could not be confirmed."));
    ASSERT_EQ(ufs->ls("saves").size(), files.size());
    for (const auto &[name, bytes] : files)
        EXPECT_EQ(ufs->read(fmt::format("saves/{}", name)).str(), bytes) << name;
}

GAME_TEST(MM8RecruitVersionProfile, DISABLED_WriteVersion1) {
    // A recruit hired under the first version of a definition is saved with that version.
    assertRecruitVersionProvider(1, {});
    createCustomProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 51u);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    auto order = tapes.custom(customProfileOrder);
    test.startTaping();
    game.tick();
    pack_test::selectRetained(game, "First Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 50}));
    game.goToGame();
    assertVersionRecruitInParty(1);
    saveCustomProfile(game, true);
    EXPECT_EQ(savedRecruitVersions("save000.mm8"), std::pair(1u, 1u));
    EXPECT_FALSE(ufs->exists("saves/save000.mm8.bak"));
}

GAME_TEST(MM8RecruitVersionProfile, DISABLED_MigrateVersion2) {
    // Raising a recruit definition's version made every save with that recruit unloadable. A definition that lists the
    // saved version as compatible now loads it, and only the next save rewrites the file, keeping the old one as backup.
    assertRecruitVersionProvider(2, {1});
    const auto before = profileSaveFiles();
    ASSERT_TRUE(before.contains("save000.mm8"));
    ASSERT_FALSE(before.contains("save000.mm8.bak"));
    loadCustomProfile(game, "save000.mm8");
    assertVersionRecruitInParty(2);
    EXPECT_EQ(profileSaveFiles(), before);
    auto version = tapes.custom([] { return pParty->pCharacters.mm8BindingForRoster(50).definitionVersion; });
    auto backup = tapes.custom([] { return ufs->exists("saves/save000.mm8.bak"); });
    test.startTaping();
    game.tick();
    saveCustomProfile(game, false);
    test.stopTaping();
    EXPECT_EQ(version, tape(2u));
    EXPECT_EQ(backup, tape(false, true));
    const auto after = profileSaveFiles();
    EXPECT_EQ(after.at("save000.mm8.bak"), before.at("save000.mm8"));
    EXPECT_EQ(after.at("autosave.mm8"), before.at("autosave.mm8"));
    EXPECT_EQ(savedRecruitVersions("save000.mm8"), std::pair(2u, 2u));
    EXPECT_EQ(savedRecruitVersions("save000.mm8.bak"), std::pair(1u, 1u));
    assertVersionRecruitInParty(2);
}

GAME_TEST(MM8RecruitVersionProfile, DISABLED_RefuseVersion3) {
    // A definition that accepts the backup's version but not the primary's refuses the slot instead of loading the
    // older backup. The Load menu hid the refused slot. It lists it, shows why it is refused and doesn't load it.
    assertRecruitVersionProvider(3, {1});
    const auto files = profileSaveFiles();
    ASSERT_TRUE(files.contains("save000.mm8.bak"));
    ASSERT_EQ(savedRecruitVersions("save000.mm8"), std::pair(2u, 2u));
    const MM8StagedSession olderBackup(Blob::fromString(files.at("save000.mm8.bak")), engine->_mm8SessionResources->view());
    ASSERT_EQ(olderBackup.party().pCharacters.mm8BindingForRoster(50).definitionVersion, 3u);
    const std::string refusal = "MM8 save needs recruit definition 'test.version:knight' version 2 for "
        "'test.version:alpha'. The loaded pack has version 3, which does not accept saves made with version 2";
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), refusal);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    EXPECT_EQ(loadMenuRefusal("save000.mm8"), refusal);
    EXPECT_EQ(loadMenuRefusal("autosave.mm8"), std::string());
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());

    auto texts = tapes.allGUIWindowsText();
    auto screen = tapes.screen();
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    test.startTaping();
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", row - slots.begin()));
    game.tick();
    game.pressGuiButton("LoadMenu_Load");
    game.tick(3); // The pressed button asks for the load on the next frame, and a started load says so on the one after.
    test.stopTaping();
    EXPECT_CONTAINS(texts.flatten(), refusal);
    EXPECT_MISSES(texts.flatten(), localization->str(LSTR_LOADING));
    EXPECT_EQ(screen, tape(SCREEN_LOADGAME));
    EXPECT_EQ(menu, tape(MENU_SAVELOAD));
    EXPECT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8RecruitVersionProfile, DISABLED_RefuseRemovedPack) {
    // Saves whose recruit pack was removed are refused with the definition they need, and keep their files.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists(mm8::customRecruitManifestPath));
    const auto files = profileSaveFiles();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    for (std::string_view slot : {"autosave.mm8", "save000.mm8"})
        EXPECT_EQ(loadMenuRefusal(slot), profileSlotRefusal(slot)) << slot;
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "MM8 save needs recruit definition 'test.version:knight' version 2 for "
        "'test.version:alpha', and no loaded recruit pack defines it");
    EXPECT_EQ(profileSlotRefusal("autosave.mm8"), "MM8 save needs recruit definition 'test.version:knight' version 1 for "
        "'test.version:alpha', and no loaded recruit pack defines it");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8RecruitVersionProfile, DISABLED_VerifyVersion2) {
    // An upgraded save loads in a fresh process with the recruit it was saved with, and loading leaves its files alone.
    assertRecruitVersionProvider(2, {1});
    const auto files = profileSaveFiles();
    loadCustomProfile(game, "save000.mm8");
    assertVersionRecruitInParty(2);
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8ClassVersionProfile, DISABLED_WriteForm1) {
    // A recruit hired with the first version of a class form is saved with that version.
    assertClassVersionProvider(1, {});
    createCustomProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 51u);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    auto order = tapes.custom(customProfileOrder);
    test.startTaping();
    game.tick();
    pack_test::selectRetained(game, "Form Knight");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    test.stopTaping();
    EXPECT_EQ(order, tape(std::vector<size_t>{0}, std::vector<size_t>{0, 50}));
    game.goToGame();
    assertFormRecruitInParty(1);
    saveCustomProfile(game, true);
    EXPECT_EQ(savedClassFormVersion("save000.mm8"), 1u);
    EXPECT_EQ(savedClassFormVersion("autosave.mm8"), 1u);
    EXPECT_FALSE(ufs->exists("saves/save000.mm8.bak"));
}

GAME_TEST(MM8ClassVersionProfile, DISABLED_MigrateForm2) {
    // Raising a class form's version made every save with a character of that form unloadable. A form that lists the
    // saved version as compatible now loads it with the saved bodies, and only the next save rewrites the file.
    assertClassVersionProvider(2, {1});
    const auto before = profileSaveFiles();
    ASSERT_TRUE(before.contains("save000.mm8"));
    ASSERT_FALSE(before.contains("save000.mm8.bak"));
    const auto saved = profileSavePacket("save000.mm8");
    const MM8StagedSession staged(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    for (const auto &entry : saved.entries())
        if (entry.name != MM8_CLASS_FORM_STATE_ENTRY)
            EXPECT_EQ(staged.originalPacket().read(entry.name).str(), saved.read(entry.name).str()) << entry.name;
    loadCustomProfile(game, "save000.mm8");
    assertFormRecruitInParty(2);
    EXPECT_EQ(profileSaveFiles(), before);
    auto form = tapes.custom([] { return pParty->pCharacters.rosterAt(50).mm8ClassForm; });
    auto backup = tapes.custom([] { return ufs->exists("saves/save000.mm8.bak"); });
    test.startTaping();
    game.tick();
    saveCustomProfile(game, false);
    test.stopTaping();
    EXPECT_EQ(form, tape(std::optional<mm8::ClassFormRef>(mm8::ClassFormRef{std::string(versionFormId), 2})));
    EXPECT_EQ(backup, tape(false, true));
    const auto after = profileSaveFiles();
    EXPECT_EQ(after.at("save000.mm8.bak"), before.at("save000.mm8"));
    EXPECT_EQ(after.at("autosave.mm8"), before.at("autosave.mm8"));
    EXPECT_EQ(savedClassFormVersion("save000.mm8"), 2u);
    EXPECT_EQ(savedClassFormVersion("save000.mm8.bak"), 1u);
    assertFormRecruitInParty(2);
}

GAME_TEST(MM8ClassVersionProfile, DISABLED_RefuseForm3) {
    // A class form that accepts the backup's version but not the primary's refuses the slot instead of loading the
    // older backup.
    assertClassVersionProvider(3, {1});
    const auto files = profileSaveFiles();
    ASSERT_TRUE(files.contains("save000.mm8.bak"));
    ASSERT_EQ(savedClassFormVersion("save000.mm8"), 2u);
    const MM8StagedSession olderBackup(Blob::fromString(files.at("save000.mm8.bak")), engine->_mm8SessionResources->view());
    ASSERT_EQ(mm8::characterClassIdentity(olderBackup.party().pCharacters.rosterAt(50)).form,
        (mm8::ClassFormRef{std::string(versionFormId), 3}));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    EXPECT_EQ(loadMenuRefusal("save000.mm8"), profileSlotRefusal("save000.mm8"));
    EXPECT_EQ(loadMenuRefusal("autosave.mm8"), std::string());
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "MM8 save needs class form 'test.version:form' version 2 for "
        "'test.version:formalpha'. The loaded class pack has version 3, which does not accept saves made with version 2");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8ClassVersionProfile, DISABLED_RefuseRemovedPack) {
    // Saves whose class pack was removed are refused with the form they need, and keep their files.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("mods/mm8/classes.json"));
    ASSERT_NE(engine->_mm8SessionResources->view().classForms, nullptr);
    EXPECT_EQ(engine->_mm8SessionResources->view().classForms->findRegistered(versionFormId), nullptr);
    const auto files = profileSaveFiles();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    for (std::string_view slot : {"autosave.mm8", "save000.mm8"})
        EXPECT_EQ(loadMenuRefusal(slot), profileSlotRefusal(slot)) << slot;
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "MM8 save needs class form 'test.version:form' version 2 for "
        "'test.version:formalpha', and no loaded class pack defines it");
    EXPECT_EQ(profileSlotRefusal("autosave.mm8"), "MM8 save needs class form 'test.version:form' version 1 for "
        "'test.version:formalpha', and no loaded class pack defines it");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8ClassVersionProfile, DISABLED_VerifyForm2) {
    // An upgraded save loads in a fresh process with the form it was saved with, and loading leaves its files alone.
    assertClassVersionProvider(2, {1});
    const auto files = profileSaveFiles();
    loadCustomProfile(game, "save000.mm8");
    assertFormRecruitInParty(2);
    EXPECT_EQ(profileSaveFiles(), files);
}
