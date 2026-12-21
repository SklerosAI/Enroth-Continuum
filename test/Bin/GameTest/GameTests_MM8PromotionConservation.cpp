#include <algorithm>
#include <bit>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ClericPromotionTestHelpers.h"
#include "MM8DarkElfPromotionTestHelpers.h"
#include "MM8DragonPromotionTestHelpers.h"
#include "MM8LichPromotionTestHelpers.h"
#include "MM8MinotaurPromotionTestHelpers.h"
#include "MM8PromotionTestHelpers.h"
#include "MM8TrollPromotionTestHelpers.h"
#include "MM8VampirePromotionTestHelpers.h"

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/Objects/Inventory.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Utility/ScopeGuard.h"

// One initialized native game runs the eight original initial promotion programmes through ordinary door and topic
// input. Every family helper below is reused unchanged. Class/occupancy/quest-bit/hand-in setup is each family's
// existing explicit fixture, never a completed reward. Declared canaries (distinct name, an award bit outside the
// eight promotion pairs 19-35, and distinctly padded equipped and grid items) are stamped on all 50 retained bodies.
// Each promotion must change exactly class, experience and the family's award pair on occupied bodies, plus the
// documented native Lich appearance/resistance transformation, and conserve every other canonical owner byte.

namespace {

using SkippedRecords = std::vector<std::vector<int>>;

// Same native plain sword identity used by GameTests_MM8Arcomage. Storage-level canary only, never a quest item.
constexpr ItemId canaryItem = static_cast<ItemId>(1);

int gridPadding(size_t roster) { return 0x01 + static_cast<int>(roster); }
int equipmentPadding(size_t roster) { return 0x81 + static_cast<int>(roster); }
AwardId canaryAward(size_t roster) { return static_cast<AwardId>(400 + roster); } // Declared opaque bit, not 19-35.
std::string canaryName(size_t roster) { return fmt::format("Canary{:02}", roster); }

bool hasPaddedItem(const CharacterInventory &inventory, bool equipment, int padding) {
    for (int index = 0; index < inventory.capacity(); ++index) {
        const auto entry = inventory.entry(index);
        if (entry && entry.zone() == (equipment ? INVENTORY_ZONE_EQUIPMENT : INVENTORY_ZONE_GRID) && entry->mm8RawRecord &&
            entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == padding)
            return true;
    }
    return false;
}

// Declared canary fixture. Family initializers clear their subjects' bags, so this is re-run after each of them and
// only replaces missing canaries. Quest hand-ins are placed first so large native items keep their usual space.
void stampCanaries() {
    ItemId equippedId = ITEM_NULL;
    for (int native = 1; native < 200; ++native) {
        const ItemId candidate = static_cast<ItemId>(native);
        if (pItemTable->items[candidate].type == ITEM_TYPE_AMULET) {
            equippedId = candidate;
            break;
        }
    }
    ASSERT_NE(equippedId, ITEM_NULL);
    const InventoryItemGeometry geometry{equippedId, mm8::liveInventoryContext().definition(equippedId).footprint};
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.name = canaryName(roster);
        body._achievedAwardsBits.set(canaryAward(roster));
        auto &inventory = body.inventory;
        if (!hasPaddedItem(inventory, false, gridPadding(roster))) {
            auto added = mm8::addItemById(&inventory, canaryItem);
            ASSERT_TRUE(added) << roster;
            ASSERT_TRUE(added->mm8RawRecord) << roster;
            added->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, gridPadding(roster));
        }
        if (!hasPaddedItem(inventory, true, equipmentPadding(roster))) {
            ASSERT_TRUE(mm8::canWear(body.uCurrentFace, body.classType, ITEM_TYPE_AMULET, std::to_underlying(equippedId)));
            auto equipped = inventory.entry(ITEM_SLOT_AMULET);
            if (!equipped) {
                auto added = mm8::addItemById(&inventory, equippedId);
                ASSERT_TRUE(added) << roster;
                const Item seed = inventory.take(added);
                equipped = inventory.tryEquip(ITEM_SLOT_AMULET, seed, geometry);
                ASSERT_TRUE(equipped) << roster;
            }
            ASSERT_TRUE(equipped->mm8RawRecord) << roster;
            equipped->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, equipmentPadding(roster));
        }
    }
}

void expectCanaries() {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    std::set<std::string> instances;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        SCOPED_TRACE(roster);
        const auto &body = pParty->pCharacters.rosterAt(roster);
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        EXPECT_FALSE(binding.instanceId.empty());
        instances.insert(binding.instanceId);
        EXPECT_EQ(body.name, canaryName(roster));
        EXPECT_TRUE(body._achievedAwardsBits[canaryAward(roster)]);
        EXPECT_TRUE(hasPaddedItem(body.inventory, false, gridPadding(roster)));
        EXPECT_TRUE(hasPaddedItem(body.inventory, true, equipmentPadding(roster)));
    }
    EXPECT_EQ(instances.size(), 50u);
}

std::string itemBytes(const Item &item) {
    const auto raw = captureMM8WorldItem(item, engine->_mm8SessionResources->view().inventory);
    return std::string(reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size());
}

// Canonical retained-owner pattern from GameTests_MM8OpusDialogue's refillRetainedOwners, applied to any body.
// Inventory is listed per physical record instead, so records that held a consumed quest item can be excluded.
std::string ownerString(const Character &body, size_t roster, const MM8PartyRecord &backing, const std::vector<int> &skipped) {
    const auto &resources = engine->_mm8SessionResources->view();
    const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
    auto record = backing.character(roster);
    captureMM8CharacterProgression(body, record, &record);
    captureMM8CharacterFlags(body, record, &record);
    captureMM8CharacterAttributes(body, record, &record);
    captureMM8CharacterConditions(body, record, &record);
    captureMM8CharacterAppearance(body, record, resources.portraits, &record);
    captureMM8CharacterRecovery(body, record, &record);
    captureMM8CharacterResistances(body, record, &record);
    replaceMM8CharacterBuffs(captureMM8CharacterBuffs(body), &record);
    replaceMM8CharacterUsage(captureMM8CharacterUsage(body), &record);
    MM8BeaconPreviews previews;
    previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
    previews.characterIdentity = binding.instanceId;
    for (int slot = 0; slot < 5; ++slot)
        if (body.vBeacons[slot])
            previews.images[slot] = body.vBeacons[slot]->image;
    captureMM8CharacterBeacons(body, record, resources.beacons, previews, &record);
    // Live portrait/talk animation is deliberately excluded, as in the canonical comparison.
    std::string value = fmt::format("{}:{}:{}:{}:{}:", binding.instanceId, binding.definitionId,
        binding.definitionVersion, binding.rosterIndex, pParty->pCharacters.mm8FirstHirePaid(roster));
    value.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
    for (int index = 0; index < body.inventory.capacity(); ++index) {
        if (std::ranges::find(skipped, index) != skipped.end()) {
            value += fmt::format("|{}:consumed", index);
            continue;
        }
        const auto entry = body.inventory.entry(index);
        if (entry) {
            const auto rect = entry.geometry();
            value += fmt::format("|{}:{}:{}:{}:{}:{}:{}:", index, std::to_underlying(entry.zone()),
                std::to_underlying(entry.slot()), rect.x, rect.y, rect.w, rect.h) + itemBytes(*entry);
        } else {
            value += fmt::format("|{}:vacant:", index) + itemBytes(body.inventory.vacantItem(index));
        }
    }
    return value;
}

std::vector<std::string> liveOwners(const MM8PartyRecord &backing, const SkippedRecords &skipped) {
    std::vector<std::string> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        result.push_back(ownerString(pParty->pCharacters.rosterAt(roster), roster, backing, skipped[roster]));
    return result;
}

std::vector<size_t> activeRosterIds() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

int countActiveItems(ItemId id) {
    int count = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters)
        for (const auto item : body.inventory.entries())
            count += item->itemId == id;
    return count;
}

struct OriginalPromotionPath {
    const char *name;
    Class source;
    Class target;
    AwardId promotedAward;
    AwardId honoraryAward;
    uint64_t promotedExperience;
    uint64_t honoraryExperience;
    std::vector<ItemId> consumed;
    bool lich = false;
};

// Exact deltas established by the existing family suites. Every other field of the copy is the pre-input body.
Character expectedBody(const Character &before, bool occupied, const OriginalPromotionPath &path) {
    Character result = before;
    if (!occupied)
        return result;
    const bool promote = before.classType == path.source;
    if (promote)
        result.classType = path.target;
    result.experience += promote ? path.promotedExperience : path.honoraryExperience;
    result._achievedAwardsBits.set(promote ? path.promotedAward : path.honoraryAward);
    if (promote && path.lich) {
        // Documented native Lich transformation, as in lich_test::expectSubject and MM8NativePromotions.
        result.uPrevFace = before.uCurrentFace;
        result.uPrevVoiceID = before.uVoiceID;
        result.uSex = engine->_mm8SessionResources->view().portraits.sexes[before.uCurrentFace];
        result.uCurrentFace = result.uSex == SEX_FEMALE ? 27 : 26;
        result.uVoiceID = result.uCurrentFace;
        for (auto field : {&Character::sResFireBase, &Character::sResAirBase, &Character::sResWaterBase, &Character::sResEarthBase})
            result.*field = std::bit_cast<int16_t>(std::max<uint16_t>(20, std::bit_cast<uint16_t>(before.*field)));
        result.sResMindBase = result.sResBodyBase = mm8::resistanceStorage(65000);
    }
    return result;
}

void conserveOriginalPromotion(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                               const MM8PartyRecord &backing, const OriginalPromotionPath &path,
                               const std::function<void()> &pressTopic) {
    SCOPED_TRACE(path.name);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    ASSERT_NO_FATAL_FAILURE(expectCanaries());
    for (ItemId id : path.consumed)
        ASSERT_GT(countActiveItems(id), 0) << std::to_underlying(id);
    const size_t rosterSize = pParty->pCharacters.rosterSize();
    std::vector<Character> before;
    SkippedRecords skipped(rosterSize);
    for (size_t roster = 0; roster < rosterSize; ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        before.push_back(body);
        for (int index = 0; index < body.inventory.capacity(); ++index)
            if (const auto entry = body.inventory.entry(index); entry && std::ranges::find(path.consumed, entry->itemId) != path.consumed.end())
                skipped[roster].push_back(index);
    }
    std::vector<std::string> expected;
    int promoted = 0;
    for (size_t roster = 0; roster < rosterSize; ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        promoted += occupied && before[roster].classType == path.source;
        expected.push_back(ownerString(expectedBody(before[roster], occupied, path), roster, backing, skipped[roster]));
    }
    ASSERT_EQ(promoted, 3); // Each family fixture's slots 0, 2 and 4 carry the source class.
    const auto baseline = liveOwners(backing, skipped);
    const auto order = activeRosterIds();
    auto owners = tapes.custom([&backing, skipped] { return liveOwners(backing, skipped); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto active = tapes.custom(activeRosterIds);
    test.startTaping();
    {
        ScopeGuard stop([&] { test.stopTaping(); });
        game.tick(); // Baseline frame before the ordinary topic press.
        ASSERT_NO_FATAL_FAILURE(pressTopic());
    }
    // One transition from the baseline frame straight to the complete result, with no partial frame between them.
    ASSERT_EQ(owners.size(), 2u);
    EXPECT_TRUE(owners.front() == baseline);
    for (size_t roster = 0; roster < rosterSize; ++roster)
        EXPECT_TRUE(owners.back()[roster] == expected[roster]) << "roster " << roster;
    EXPECT_EQ(held, tape(ITEM_NULL));
    EXPECT_EQ(active, tape(order));
    for (ItemId id : path.consumed)
        EXPECT_EQ(countActiveItems(id), 0) << std::to_underlying(id);
}

} // namespace

GAME_TEST(MM8PromotionConservation, EightOriginalInitialPromotionsConserveEveryRetainedOwnerInOneGame) {
    createNativePromotionHero(game);
    const bool fix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] {
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(fix);
        engine->config->debug.NoDamage.setValue(noDamage);
    });
    // Same declared settings as every family fixture. NoDamage is late-map access protection, not combat/travel proof.
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    game.runGameRoutine([] { stampCanaries(); });
    ASSERT_NO_FATAL_FAILURE(expectCanaries());
    const MM8PartyRecord backing = [] {
        if (const auto packet = retainMM8SessionPacket(*pParty))
            return MM8PartyRecord(packet->read("party.bin"));
        return retainMM8NewSessionBacking(*pParty);
    }();

    // 1. Knight: d16 house179 NPC19 topic58. Fixture resets Q21/Q22, keeping the original Knight and Dragon placements.
    game.runGameRoutine([] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); stampCanaries(); });
    ASSERT_NO_FATAL_FAILURE(enterAuthoredPromotionHouse(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"knight", CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION, promotionAward, honoraryAward, 50000, 35000, {promotionItem}},
        [&] { pressPromotionChoice(game, initialPromotionTopic); }));
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);

    // 2. Dragon: d17 main cave house178 NPC21 topic62, selected incoming placement and no Q22 relocation.
    game.runGameRoutine([] {
        dragon_test::initializeNative();
        dragon_test::giveItem(dragon_test::order[0]);
        stampCanaries();
    });
    ASSERT_NO_FATAL_FAILURE(dragon_test::prepareSite(game, dragon_test::Site::MAIN_CAVE));
    ASSERT_NO_FATAL_FAILURE(dragon_test::enterHouse(game, dragon_test::Site::MAIN_CAVE));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"dragon", CLASS_MM8_DRAGON, *mm8::engineClass(15), dragon_test::promotedAward, dragon_test::dragonHonoraryAward,
            35000, 25000, {dragon_test::questItem}},
        [&] { dragon_test::choose(game, dragon_test::Site::MAIN_CAVE, dragon_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[dragon_test::activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[dragon_test::mainNpc].dialogue_3_evt_id, dragon_test::followupEvent);

    // 3. Minotaur: d24 house418 NPC71, declared Q23 door fixture, actual bootstrap69 then topic71.
    game.runGameRoutine([] {
        minotaur_test::initializeNative();
        minotaur_test::giveItem(minotaur_test::order[0]);
        minotaur_test::giveItem(minotaur_test::order[0], minotaur_test::secondQuestItem);
        stampCanaries();
    });
    ASSERT_NO_FATAL_FAILURE(minotaur_test::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"minotaur", CLASS_MM8_MINOTAUR, *mm8::engineClass(9), minotaur_test::promotedAward,
            minotaur_test::minotaurHonoraryAward, 35000, 25000, {minotaur_test::questItem, minotaur_test::secondQuestItem}},
        [&] { minotaur_test::choose(game, minotaur_test::initialEvent); }));
    EXPECT_TRUE(pParty->_questBits[minotaur_test::completedQuest]);
    EXPECT_FALSE(pParty->_questBits[minotaur_test::activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[minotaur_test::npcId].dialogue_1_evt_id, minotaur_test::followupEvent);

    // 4. Troll: out04 house339 NPC56 topic36, no hand-in. Its fixture keeps native recruit12 inactive.
    game.runGameRoutine([] { troll_test::initializeNative(); stampCanaries(); });
    ASSERT_NO_FATAL_FAILURE(troll_test::enterHouse(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"troll", CLASS_MM8_TROLL, *mm8::engineClass(7), troll_test::promotedAward, troll_test::trollHonoraryAward,
            35000, 25000, {}},
        [&] { troll_test::choose(game, troll_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[troll_test::activeQuest]);
    EXPECT_FALSE(pParty->_questBits[troll_test::recruitQuest]);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(12));
    EXPECT_EQ(pNPCStats->pNPCData[troll_test::initialNpc].dialogue_2_evt_id, troll_test::postEvent);
    EXPECT_EQ(pNPCStats->pNPCData[troll_test::followupNpc].dialogue_1_evt_id, troll_test::followupEvent);

    // 5. Cleric: out07 house390 NPC72, actual bootstrap78 then topic81.
    game.runGameRoutine([] { cleric_test::initializeNative(); cleric_test::giveItem(cleric_test::order[0]); stampCanaries(); });
    ASSERT_NO_FATAL_FAILURE(cleric_test::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"cleric", CLASS_MM8_CLERIC, *mm8::engineClass(3), cleric_test::promotedAward, cleric_test::clericHonoraryAward,
            35000, 25000, {cleric_test::questItem}},
        [&] { cleric_test::choose(game, cleric_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[cleric_test::activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[cleric_test::npcId].dialogue_3_evt_id, cleric_test::followupEvent);

    // 6. Dark Elf: out07 street NPC55 after the actual decoration132 rescue click. The rescue item is the helper's
    // declared hand-in and is consumed by the rescue itself, before the conserved promotion window.
    game.runGameRoutine([] { dark_elf_test::initializeNative(); stampCanaries(); });
    ASSERT_NO_FATAL_FAILURE(dark_elf_test::rescue(game));
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"dark elf", CLASS_MM8_DARK_ELF, *mm8::engineClass(11), dark_elf_test::promotedAward,
            dark_elf_test::darkElfHonoraryAward, 35000, 25000, {}},
        [&] { dark_elf_test::choose(game, dark_elf_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[dark_elf_test::activeQuest]);
    EXPECT_TRUE(pParty->_questBits[dark_elf_test::completionQuest]);
    EXPECT_TRUE(pParty->_questBits[dark_elf_test::rescueQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[dark_elf_test::initialNpc].dialogue_2_evt_id, dark_elf_test::postEvent);
    EXPECT_EQ(pNPCStats->pNPCData[dark_elf_test::followupNpc].dialogue_3_evt_id, dark_elf_test::followupEvent);

    // 7. Vampire: out06 house360 NPC75, selected D21 exit placement, actual bootstrap83 then topic90.
    game.runGameRoutine([] {
        vampire_test::initializeNative();
        vampire_test::giveItem(vampire_test::order[0]);
        vampire_test::giveItem(vampire_test::order[0], vampire_test::secondQuestItem);
        stampCanaries();
    });
    ASSERT_NO_FATAL_FAILURE(vampire_test::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"vampire", CLASS_MM8_VAMPIRE, *mm8::engineClass(13), vampire_test::promotedAward,
            vampire_test::vampireHonoraryAward, 35000, 25000, {vampire_test::questItem, vampire_test::secondQuestItem}},
        [&] { vampire_test::choose(game, vampire_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[vampire_test::activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[vampire_test::npcId].dialogue_2_evt_id, vampire_test::followupEvent);
    EXPECT_EQ(pNPCStats->pNPCData[vampire_test::npcId].dialogue_3_evt_id, lich_test::followupEvent);

    // 8. Lich: out06 house355 NPC74, actual bootstrap86 then topic89. One jar per Necromancer as in MM8NativePromotions.
    game.runGameRoutine([] {
        lich_test::initializeNative();
        lich_test::giveItem(lich_test::order[0]);
        for (size_t slot = 0; slot < lich_test::order.size(); slot += 2)
            lich_test::giveItem(lich_test::order[slot], lich_test::jar);
        stampCanaries();
    });
    ASSERT_NO_FATAL_FAILURE(lich_test::openInitial(game));
    ASSERT_NO_FATAL_FAILURE(conserveOriginalPromotion(game, test, tapes, backing,
        {"lich", CLASS_MM8_NECROMANCER, CLASS_MM8_LICH, lich_test::promotedAward, lich_test::lichHonoraryAward,
            35000, 25000, {lich_test::questItem, lich_test::jar}, true},
        [&] { lich_test::choose(game, lich_test::initialEvent); }));
    EXPECT_FALSE(pParty->_questBits[lich_test::activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[lich_test::initialNpc].dialogue_1_evt_id, 742);
    EXPECT_EQ(pNPCStats->pNPCData[lich_test::followupNpc].dialogue_3_evt_id, lich_test::followupEvent);

    testing::Test::RecordProperty("original_promotion_paths", 8);
    testing::Test::RecordProperty("conserved_retained_owners", 50);
}
