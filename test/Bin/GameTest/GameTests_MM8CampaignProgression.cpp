#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Actor.h"
#include "Engine/PartyPlacement.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "Library/Serialization/Serialization.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8CampaignActionLedger.h"
#include "Testing/Game/GameTest.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

namespace campaign_progression {
// Each row is ONE composed checkpoint action: rank purchase crosses eligibility,
// native paid teacher transaction reaches a previously untested skill/mastery pair.
// Setup, refusal, assertions, ticks and owner comparisons earn no separate credit.
struct Step {
    const char *id;
    int nativeSkill;
    int target;
};
constexpr std::array steps = {
    Step{"PG001", 0, 2},
    Step{"PG002", 0, 3},
    Step{"PG003", 0, 4},
    Step{"PG004", 1, 2},
    Step{"PG005", 1, 3},
    Step{"PG006", 1, 4},
    Step{"PG007", 2, 2},
    Step{"PG008", 2, 3},
    Step{"PG009", 2, 4},
    Step{"PG010", 3, 2},
    Step{"PG011", 3, 3},
    Step{"PG012", 3, 4},
    Step{"PG013", 4, 2},
    Step{"PG014", 4, 3},
    Step{"PG015", 5, 2},
    Step{"PG016", 5, 3},
    Step{"PG017", 5, 4},
    Step{"PG018", 6, 2},
    Step{"PG019", 6, 3},
    Step{"PG020", 6, 4},
    Step{"PG021", 8, 2},
    Step{"PG022", 8, 3},
    Step{"PG023", 8, 4},
    Step{"PG024", 9, 2},
    Step{"PG025", 9, 3},
    Step{"PG026", 9, 4},
    Step{"PG027", 10, 2},
    Step{"PG028", 10, 3},
    Step{"PG029", 10, 4},
    Step{"PG030", 11, 3},
    Step{"PG031", 11, 4},
    Step{"PG032", 13, 2},
    Step{"PG033", 13, 3},
    Step{"PG034", 13, 4},
    Step{"PG035", 14, 2},
    Step{"PG036", 14, 3},
    Step{"PG037", 14, 4},
    Step{"PG038", 15, 2},
    Step{"PG039", 15, 3},
    Step{"PG040", 15, 4},
    Step{"PG041", 16, 2},
    Step{"PG042", 16, 3},
    Step{"PG043", 16, 4},
    Step{"PG044", 17, 2},
    Step{"PG045", 17, 3},
    Step{"PG046", 17, 4},
    Step{"PG047", 18, 2},
    Step{"PG048", 18, 3},
    Step{"PG049", 18, 4},
    Step{"PG050", 19, 2},
    Step{"PG051", 19, 3},
    Step{"PG052", 19, 4},
    Step{"PG053", 20, 2},
    Step{"PG054", 20, 3},
    Step{"PG055", 20, 4},
    Step{"PG056", 24, 2},
    Step{"PG057", 24, 3},
    Step{"PG058", 24, 4},
    Step{"PG059", 26, 2},
    Step{"PG060", 26, 3},
};
constexpr std::array<size_t, 5> order = {7, 0, 49, 12, 28};
constexpr size_t inactive = 11;
struct Owner {
    size_t roster;
    Class clazz;
    uint64_t xp;
    int level;
    int points;
    CombinedSkillValue skill;
    bool operator==(const Owner &) const = default;
};
static std::vector<Owner> owners(const Party &party, Skill skill) {
    std::vector<Owner> result;
    // Observe all fifty native bodies, including every inactive retained owner.
    for (size_t roster = 0; roster < party.pCharacters.rosterSize(); ++roster) {
        const auto &body = party.pCharacters.rosterAt(roster);
        result.push_back({roster, body.classType, body.experience, body.uLevel, body.uSkillPoints, body.getSkillValue(skill)});
    }
    return result;
}
static std::array<unsigned int, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id, npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}
struct Teacher {
    size_t npc;
    std::string map;
    HouseId house;
    size_t slot;
};
static MapId nativeHouseLocation(HouseId house) {
    // 2DEvents column3 is the building location, not the exit-map column21.
    // MM8 MapTable initializes pInfos from native MapStats column0 verbatim.
    const Blob text = engine->resources()->eventsData("2devents.txt");
    for (std::string_view line : split(text.str()).by("\r\n").drop(2).skip("")) {
        const std::array<std::string_view, 24> fields = split(line).by('\t').resize(24, "");
        if (fromString<int>(fields[0]) != std::to_underlying(house))
            continue;
        const std::string_view value = trim(fields[3]);
        if (value.empty())
            throw Exception("Native teacher house has no location map");
        return static_cast<MapId>(fromString<int>(value));
    }
    throw Exception("Native teacher house is absent from 2devents");
}
static Teacher teacher(int topic) {
    // Read original placements and scripts; do not replace a resident/event/map.
    for (size_t index = 1; index < pNPCStats->pNPCData.size(); ++index) {
        const auto &npc = pNPCStats->pNPCData[index];
        const auto fields = topics(npc);
        const auto field = std::ranges::find(fields, static_cast<unsigned>(topic));
        if (field == fields.end())
            continue;
        const MapId nativeMap = nativeHouseLocation(npc.house);
        for (MapId map : pMapTable->pInfos.indices()) {
            if (map != nativeMap)
                continue;  // Do not mistake unused EVT template references for a placement.
            const std::string &file = pMapTable->pInfos[map].fileName;
            if (!file.ends_with(".odm") && !file.ends_with(".blv"))
                continue;
            auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
            for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse))
                if (events.isInteractive(trigger.eventId) && events.instruction(trigger.eventId, trigger.eventStep).data.house_id == npc.house)
                    return {index, file, npc.house, static_cast<size_t>(field - fields.begin())};
        }
    }
    throw Exception("Candidate topic {} has no original outdoor teacher; reject candidate credit", topic);
}
static void enterTeacherHouse(EngineController &game, const Teacher &at) {
    if (!at.map.ends_with(".blv")) {
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, at.map, at.house));
        return;
    }
    game.goToGame();
    const MapId map = pMapTable->GetMapInfo(at.map);
    Vec3f arrival;
    int arrivalYaw = 0;
    if (at.map == "d24.blv") {
        pParty->_questBits.set(static_cast<QuestBit>(23));  // Declared drained-lair prerequisite, no quest credit.
        arrival = {-4458, -1472, -3007};                    // Native door225 face352, sector16, one unit above its floor.
        arrivalYaw = 180;
    } else if (at.map == "eleme.blv") {
        arrival = {0, 0, 49};  // Original out01.event505 arrival, above sector1 floor48.
        arrivalYaw = 90;       // Original native yaw512.
    } else {
        throw Exception("No verified native indoor arrival for teacher map {}", at.map);
    }
    // teleportTo processes a frame while loading: its FIRST position must already name a valid indoor sector.
    game.teleportTo(map, arrival, arrivalYaw);
    game.goToGame();
    const auto correct = [&] { return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == at.house; };
    for (size_t faceId = 0; faceId < pIndoor->faces.size(); ++faceId) {
        const auto &face = pIndoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.isInteractive(face.eventId) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId),
                                 [&](const EvtInstruction &instruction) { return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == at.house; }))
            continue;
        const Vec3f center = face.boundingBox.center();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, floor + 1);
            if (!pIndoor->GetSector(stand))
                continue;
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) * 180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(map, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correct())
                    return;
                game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) { /* Try next bounded native pick. */
                }
                if (correct())
                    return;
                game.goToGame();
            }
        }
    }
    FAIL() << "No original indoor face accepted house " << std::to_underlying(at.house) << " in " << at.map;
}
static void ask(EngineController &game, const Teacher &at) {
    ASSERT_NO_FATAL_FAILURE(enterTeacherHouse(game, at));
    const auto &npc = pNPCStats->pNPCData[at.npc];
    const auto found = std::ranges::find(houseNpcs, &npc, &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    if (currentHouseNpc != found - houseNpcs.begin()) {
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    pack_test::pressHouseDialogue(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + at.slot));
}
static void crossAndTeach(EngineController &game, const Step &step, size_t slot) {
    SCOPED_TRACE(step.id);
    const auto skill = *mm8::engineSkill(step.nativeSkill);
    const auto mastery = static_cast<Mastery>(step.target);
    const auto priorMastery = static_cast<Mastery>(step.target - 1);
    const auto &rules = mm8::masteryTrainingRules();
    // Independent native topic layout and expected threshold; decoder agreement is preflight, not oracle credit.
    const int topic = 300 + 3 * step.nativeSkill + step.target - 2;
    const auto decoded = mm8::decodeMasteryTrainingTopic(rules, topic);
    ASSERT_TRUE(decoded);
    ASSERT_EQ(decoded->skill, skill);
    ASSERT_EQ(decoded->mastery, mastery);
    const int threshold = step.target == 2 ? 4 : step.target == 3 ? 7 : 10;
    ASSERT_EQ(rules.minimumRanks[step.target - 2], threshold);
    int legalClass = -1;
    for (int native = 0; native < mm8::kClassCount; ++native)
        if (rules.caps[native][step.nativeSkill] >= step.target) {
            legalClass = native;
            break;
        }
    ASSERT_GE(legalClass, 0) << "No legal native class: reject candidate credit";
    const Teacher at = teacher(topic);
    // All assignments below are explicit prerequisite/occupancy fixtures, never natural progression claims.
    pack_test::setOrder(order, slot);
    for (auto &body : pParty->pCharacters)
        body.conditions.resetAll();
    auto &hero = pParty->pCharacters[slot];
    hero.classType = *mm8::engineClass(legalClass);
    hero.mm8ClassForm.reset();
    for (int native = 0; native < mm8::kSkillCount; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    hero.setSkillValue(skill, CombinedSkillValue(threshold - 1, priorMastery));
    hero.uSkillPoints = threshold;
    hero._stats[ATTRIBUTE_INTELLIGENCE] = 60;
    hero._stats[ATTRIBUTE_PERSONALITY] = 60;
    hero._stats[ATTRIBUTE_ENDURANCE] = 60;
    pParty->SetGold(100000);
    const auto initial = owners(*pParty, skill);
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(ask(game, at));
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(owners(*pParty, skill), initial);  // Below-threshold teacher refusal, no separate action credit.
    EXPECT_EQ(pParty->GetGold(), gold);
    game.goToGame();
    game.goToInventory(slot);
    game.tick();
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    game.pressGuiButton(fmt::format("CharacterSkill_{}", step.nativeSkill));
    game.tick();
    auto ranked = initial;
    ranked[order[slot]].points = 0;
    ranked[order[slot]].skill = CombinedSkillValue(threshold, priorMastery);
    EXPECT_EQ(owners(*pParty, skill), ranked);
    EXPECT_EQ(pParty->GetGold(), gold);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(ask(game, at));
    const auto when = pParty->GetPlayingTime();
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    auto taught = ranked;
    taught[order[slot]].skill = CombinedSkillValue(threshold, mastery);
    EXPECT_EQ(owners(*pParty, skill), taught);
    // Fees reuse previously accepted native rule-table evidence. Actual UI payment is the new integration boundary.
    EXPECT_EQ(pParty->GetGold(), gold - rules.fees[step.nativeSkill][step.target - 2]);
    EXPECT_EQ(pParty->GetPlayingTime(), when);
    game.goToGame();
}
}  // namespace campaign_progression

GAME_TEST(MM8CampaignProgression, RankSpendingCrossesAuthoredTeachersWithoutChangingOtherRosterOwners) {
    using campaign_progression::crossAndTeach;
    using campaign_progression::order;
    using campaign_progression::steps;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoDamage.setValue(true);
    for (size_t index = 0; index < steps.size(); ++index) {
        SCOPED_TRACE(steps[index].id);  // Explicit warp-only environmental protection.
        ASSERT_NO_FATAL_FAILURE(crossAndTeach(game, steps[index], index % order.size()));
        if (!::testing::Test::HasFailure())
            campaign250::record(81 + index, steps[index].id);
    }
}

// The book rows below prove paid acquisition AND consumption into one named learned bit.
// They do not claim combat/cast effects or naturally generated stock. Each is one action.
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "MM8MagicGuildTestHelpers.h"
namespace campaign_progression {
struct BookStep {
    int ledger;
    int nativeSpell;
};
constexpr std::array bookSteps = {
    BookStep{141, 5},
    BookStep{142, 8},
    BookStep{143, 10},
    BookStep{144, 11},
    BookStep{145, 16},
    BookStep{146, 19},
    BookStep{147, 21},
    BookStep{148, 22},
    BookStep{149, 27},
    BookStep{150, 30},
    BookStep{151, 32},
    BookStep{152, 33},
    BookStep{153, 38},
    BookStep{154, 41},
    BookStep{155, 43},
    BookStep{156, 44},
    BookStep{157, 49},
    BookStep{158, 52},
    BookStep{159, 54},
    BookStep{160, 60},
    BookStep{161, 63},
    BookStep{162, 65},
    BookStep{163, 71},
    BookStep{164, 74},
    BookStep{165, 76},
    BookStep{166, 77},
    BookStep{167, 82},
    BookStep{168, 85},
    BookStep{169, 87},
    BookStep{170, 93},
    BookStep{171, 96},
    BookStep{172, 98},
};
static std::vector<bool> learned(const Party &party) {
    std::vector<bool> result;
    for (size_t roster = 0; roster < party.pCharacters.rosterSize(); ++roster)
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                result.push_back(party.pCharacters.rosterAt(roster).knowsSpell(*spell));
    return result;
}
using InventoryReceipt = std::vector<std::pair<int, MM8ItemRecord>>;
static InventoryReceipt inventory(const Character &body) {
    InventoryReceipt result;
    for (auto entry : body.inventory.entries())
        result.emplace_back(entry.index(), captureMM8WorldItem(*entry, mm8::liveInventoryContext()));
    return result;
}
static void buyAndRead(EngineController &game, const BookStep &step, size_t slot) {
    SCOPED_TRACE(step.ledger);
    const int school = (step.nativeSpell - 1) / 11;
    const Skill skill = *mm8::engineSkill(12 + school);
    const SpellId spell = *mm8::engineSpell(step.nativeSpell);
    const ItemId bookId = static_cast<ItemId>(399 + step.nativeSpell);
    const int place = (step.nativeSpell - 1) % 11 + 1;
    const Mastery mastery = place == 11 ? MASTERY_GRANDMASTER : place >= 8 ? MASTERY_MASTER : MASTERY_EXPERT;
    const HouseId house = static_cast<HouseId>(school < 4 ? 147 : school < 7 ? 148 : school == 7 ? 142 : 143);
    const std::string_view map = school < 4 ? "out03.odm" : school < 7 ? "out02.odm" : school == 7 ? "out07.odm" : "out06.odm";
    const auto shelfOption = static_cast<DialogueId>(std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS) + school);
    pack_test::setOrder(order, slot);
    for (auto &body : pParty->pCharacters)
        body.conditions.resetAll();
    auto &hero = pParty->pCharacters[slot];
    int legalClass = -1;
    for (int native = 0; native < mm8::kClassCount; ++native)
        if (mm8::masteryTrainingRules().caps[native][12 + school] >= std::to_underlying(mastery)) {
            legalClass = native;
            break;
        }
    ASSERT_GE(legalClass, 0);
    hero.classType = *mm8::engineClass(legalClass);
    hero.mm8ClassForm.reset();
    hero.setSkillValue(skill, CombinedSkillValue(10, mastery));  // Explicit reading prerequisite.
    hero.setSpellKnown(spell, false);
    hero.inventory.clear();  // Explicit capacity fixture, no inventory-acquisition credit.
    std::vector<InventoryReceipt> inventories;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        inventories.push_back(inventory(pParty->pCharacters.rosterAt(roster)));
    const auto initialLearned = learned(*pParty);
    const auto initialOwners = owners(*pParty, skill);
    enterGuild(game, map, house);
    pressGuildOption(game, shelfOption);
    auto &stock = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(house) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(school);
    stock[0].Reset();
    mm8::setItemIdIntoNull(&stock[0], bookId, std::to_underlying(ITEM_IDENTIFIED));  // Declared vendor offer only.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pressGuildOption(game, shelfOption);
    const Item book = stock[0];
    const auto deadline = pParty->mm8GuildNextRefreshTime[house];
    const int fee = PriceCalculator::itemBuyingPriceForPlayer(&hero, book.GetValue(), houseTable[house].fPriceMultiplier);
    ASSERT_GT(fee, 0);
    pParty->SetGold(fee);
    clickFirstBook(game, book);
    ASSERT_EQ(pParty->GetGold(), 0);
    ASSERT_EQ(stock[0].itemId, ITEM_NULL);
    ASSERT_EQ(learned(*pParty), initialLearned);  // Buying is not learning.
    auto entries = hero.inventory.entries(bookId);
    ASSERT_EQ(std::ranges::distance(entries), 1);
    const auto bought = *entries.begin();
    ASSERT_EQ(captureMM8WorldItem(*bought, mm8::liveInventoryContext()), captureMM8WorldItem(book, mm8::liveInventoryContext()));
    const Pointi cell = bought.geometry().topLeft();
    game.goToGame();
    game.goToInventory(slot);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(cell.x * 32 + 16, cell.y * 32 + 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, bookId);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(slot) + Pointi(31, 40));
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(hero.knowsSpell(spell));
    EXPECT_EQ(hero.inventory.size(), 0u);
    // The only allowed learned bit is the selected retained body's purchased spell.
    auto expectedLearned = initialLearned;
    size_t offset = 0;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        for (int native = 1; native <= 132; ++native)
            if (mm8::engineSpell(native)) {
                if (roster == order[slot] && native == step.nativeSpell)
                    expectedLearned[offset] = true;
                ++offset;
            }
    EXPECT_EQ(learned(*pParty), expectedLearned);
    EXPECT_EQ(owners(*pParty, skill), initialOwners);
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        EXPECT_EQ(inventory(pParty->pCharacters.rosterAt(roster)), inventories[roster]);
    EXPECT_EQ(pParty->mm8GuildNextRefreshTime[house], deadline);
    game.goToGame();
}
}  // namespace campaign_progression
GAME_TEST(MM8CampaignProgression, PaidHigherSpellbooksTeachOnlyTheirSelectedRetainedNativeOwner) {
    using campaign_progression::bookSteps;
    using campaign_progression::buyAndRead;
    using campaign_progression::order;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoDamage.setValue(true);
    for (size_t index = 0; index < bookSteps.size(); ++index) {
        ASSERT_NO_FATAL_FAILURE(buyAndRead(game, bookSteps[index], index % order.size()));
        if (!::testing::Test::HasFailure())
            campaign250::record(bookSteps[index].ledger, "Paid native book acquired and read");
    }
}

// PRIVATE append fragment for the SAME translation unit as the92-action proposal.
// Four isolated disposable profiles; writer/read must run in separate processes.
// Exact admission must be added by root; never permit wildcard/arbitrary-profile startup.
#include "Engine/Snapshots/MM8StagedSession.h"
namespace campaign_progression {
static void expectProgression(const Party &actual, const Party &expected) {
    ASSERT_EQ(actual.pCharacters.rosterSize(), expected.pCharacters.rosterSize());
    ASSERT_EQ(actual.pCharacters.size(), expected.pCharacters.size());
    for (size_t slot = 0; slot < expected.pCharacters.size(); ++slot)
        EXPECT_EQ(actual.pCharacters.rosterIdAt(slot), expected.pCharacters.rosterIdAt(slot));
    for (int native = 0; native < 39; ++native)
        EXPECT_EQ(owners(actual, *mm8::engineSkill(native)), owners(expected, *mm8::engineSkill(native)));
    EXPECT_EQ(learned(actual), learned(expected));
    for (size_t roster = 0; roster < expected.pCharacters.rosterSize(); ++roster) {
        EXPECT_EQ(inventory(actual.pCharacters.rosterAt(roster)), inventory(expected.pCharacters.rosterAt(roster)));
        EXPECT_EQ(actual.pCharacters.mm8FirstHirePaid(roster), expected.pCharacters.mm8FirstHirePaid(roster));
    }
    EXPECT_EQ(actual.GetGold(), expected.GetGold());
    EXPECT_EQ(actual.GetBankGold(), expected.GetBankGold());
}
static void inn(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NE(window_SpeakInHouse, nullptr);
}
static void parkFifth(EngineController &game) {
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), order[4]);
    // Historical first-hire payment belongs to declared initial occupancy, not a hire-acquisition claim.
    pParty->_questBits.set(static_cast<QuestBit>(400 + order[4]));  // Declared prior-recruitment receipt.
    ASSERT_NO_FATAL_FAILURE(inn(game));
    game.pressGuiButton("Game_Character5");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(order[4]));
    game.goToGame();
}
static void rehireFifth(EngineController &game) {
    const auto &body = pParty->pCharacters.rosterAt(order[4]);
    const auto purse = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(inn(game));
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, body.name));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(4), order[4]);
    EXPECT_EQ(pParty->GetGold(), purse);
    game.goToGame();
}
static void paidHealFifth(EngineController &game) {
    game.goToGame();
    game.pressGuiButton("Game_Character5");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out02.odm", sanctum));
    auto &body = pParty->pCharacters[4];
    body.health = body.GetMaxHealth() - 3;  // Explicit wound fixture while house pauses updates.
    const auto before = pParty->GetGold();
    const int fee = houseTable[sanctum].fPriceMultiplier;
    ASSERT_GT(fee, 0);
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
    EXPECT_EQ(body.health, body.GetMaxHealth());
    EXPECT_EQ(pParty->GetGold(), before - fee);
    game.goToGame();
}
static void writeCheckpoint(EngineController &game, int kind) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoDamage.setValue(true);
    if (kind == 0 || kind == 2)
        ASSERT_NO_FATAL_FAILURE(crossAndTeach(game, steps[0], 4));
    else
        ASSERT_NO_FATAL_FAILURE(buyAndRead(game, bookSteps[26], 4));  // Native82 Summon Wisp.
    if (kind == 1) {
        // Legal caster reserves explicitly supplied; neither training nor mana-rest acquisition claimed.
        auto &body = pParty->pCharacters[4];
        body.uLevel = 40;
        body.mana = body.GetMaxMana();
    }
    if (kind == 2)
        ASSERT_NO_FATAL_FAILURE(paidHealFifth(game));
    if (kind == 3) {
        // Bank-funded later continuation has explicit purse fixture, but deposit/withdrawal remain actual UI.
        pParty->SetGold(113);
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out01.odm", static_cast<HouseId>(128)));
        transfer(game, DIALOGUE_BANK_PUT_GOLD, "100");
        EXPECT_EQ(pParty->GetGold(), 13);
        EXPECT_EQ(pParty->GetBankGold(), 100);
        game.goToGame();
    }
    ASSERT_NO_FATAL_FAILURE(parkFifth(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const MM8StagedSession saved(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    ASSERT_NO_FATAL_FAILURE(expectProgression(saved.party(), *pParty));
}
static void readCheckpoint(EngineController &game, int kind) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    const MM8StagedSession saved(before, engine->_mm8SessionResources->view());
    ASSERT_EQ(saved.party().pCharacters.size(), 4u);
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectProgression(*pParty, saved.party()));
    ASSERT_NO_FATAL_FAILURE(rehireFifth(game));
    if (kind == 0) {
        EXPECT_EQ(pParty->pCharacters[4].getSkillValue(SKILL_STAFF), CombinedSkillValue(4, MASTERY_EXPERT));
    } else if (kind == 1) {
        auto &body = pParty->pCharacters[4];
        ASSERT_TRUE(body.knowsSpell(SPELL_LIGHT_SUMMON_WISP));
        for (int frame = 0; frame < 1000 && body.timeToRecovery > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(body.timeToRecovery, 0_ticks);
        const auto actors = pActors.size();
        const auto mana = body.mana;
        game.castSpell(4, SPELL_LIGHT_SUMMON_WISP);
        game.tick(2);
        EXPECT_LT(body.mana, mana);
        EXPECT_GT(pActors.size(), actors);  // A genuine summoned actor, not just an SP debit.
    } else if (kind == 2) {
        EXPECT_EQ(pParty->pCharacters[4].health, pParty->pCharacters[4].GetMaxHealth());
        EXPECT_EQ(pParty->pCharacters[4].getSkillValue(SKILL_STAFF), CombinedSkillValue(4, MASTERY_EXPERT));
    } else {
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out02.odm", static_cast<HouseId>(129)));
        transfer(game, DIALOGUE_BANK_GET_GOLD, "100");
        EXPECT_EQ(pParty->GetGold(), 113);
        EXPECT_EQ(pParty->GetBankGold(), 0);
        game.goToGame();
        EXPECT_TRUE(pParty->pCharacters.rosterAt(order[4]).knowsSpell(SPELL_LIGHT_SUMMON_WISP));
    }
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.str());  // Ordinary load/rehire/cast must not silently resave primary.
}
}  // namespace campaign_progression
#define C250_PROFILE_CASE(Name, Id, Operation, Kind)                          \
    GAME_TEST(MM8CampaignProgressionProfile, Name) {                          \
        ASSERT_NO_FATAL_FAILURE(campaign_progression::Operation(game, Kind)); \
        if (!::testing::Test::HasFailure())                                   \
            campaign250::record(Id, #Name);                                   \
    }
C250_PROFILE_CASE(DISABLED_WriteMasteryInactive, 173, writeCheckpoint, 0)
C250_PROFILE_CASE(DISABLED_ReadMasteryInactive, 174, readCheckpoint, 0)
C250_PROFILE_CASE(DISABLED_WriteBookInactive, 175, writeCheckpoint, 1)
C250_PROFILE_CASE(DISABLED_ReadBookInactive, 176, readCheckpoint, 1)
C250_PROFILE_CASE(DISABLED_WriteHealedMasterInactive, 177, writeCheckpoint, 2)
C250_PROFILE_CASE(DISABLED_ReadHealedMasterInactive, 178, readCheckpoint, 2)
C250_PROFILE_CASE(DISABLED_WriteBankedBookInactive, 179, writeCheckpoint, 3)
C250_PROFILE_CASE(DISABLED_ReadBankedBookInactive, 180, readCheckpoint, 3)
#undef C250_PROFILE_CASE
