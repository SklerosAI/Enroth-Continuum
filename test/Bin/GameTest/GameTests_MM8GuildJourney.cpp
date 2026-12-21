#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"

#include "Utility/ScopeGuard.h"

namespace guild_journey_test {

struct Stock {
    std::array<std::string, 34> rows;
    std::array<int64_t, 34> deadlines;
    bool operator==(const Stock &) const = default;
};

static std::string itemBytes(const Item &item) {
    const auto raw = item.mm8RawRecord ? captureMM8WorldItem(item, engine->_mm8SessionResources->view().inventory) :
        captureMM8DefaultNullItem(item);
    return {reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size()};
}

static Stock stock() {
    Stock result;
    for (int row = 0; row < 34; ++row) {
        const auto house = static_cast<HouseId>(139 + row);
        result.deadlines[row] = pParty->mm8GuildNextRefreshTime[house].ticks();
        for (const auto &group : pParty->mm8SpellBooksInGuilds[row])
            for (const auto &item : group)
                result.rows[row] += itemBytes(item);
    }
    return result;
}

static std::vector<std::string> retainedOwners(const MM8PartyRecord &backing, const Character *expectedHero = nullptr) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<std::string> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        const auto &body = roster == 0 && expectedHero ? *expectedHero : pParty->pCharacters.rosterAt(roster);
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
        captureMM8Inventory(body.inventory, record, resources.inventory, &record);
        // Talk/portrait presentation is not a retained character owner.
        std::string bytes = fmt::format("{}:{}:{}:{}:{}:", binding.instanceId, binding.definitionId,
            binding.definitionVersion, binding.rosterIndex, pParty->pCharacters.mm8FirstHirePaid(roster));
        bytes.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        result.push_back(std::move(bytes));
    }
    return result;
}

static std::vector<int> menu() {
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse || !pDialogueWindow)
        return {};
    std::vector<int> result = {std::to_underlying(window_SpeakInHouse->houseId()),
        std::to_underlying(window_SpeakInHouse->currentDialogue())};
    for (const auto *button : pDialogueWindow->vButtons)
        if (button->id.starts_with("HouseDialogue_Option"))
            result.push_back(static_cast<int>(button->msg_param));
    return result;
}

static std::vector<int> shelf() {
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse ||
        !isGuildBuyBooksDialogue(window_SpeakInHouse->currentDialogue()))
        return {};
    const int house = std::to_underlying(window_SpeakInHouse->houseId());
    const int school = std::to_underlying(window_SpeakInHouse->currentDialogue()) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS);
    std::vector<int> result = {house, school};
    for (const auto &item : pParty->mm8SpellBooksInGuilds.at(house - 139).at(school))
        result.push_back(std::to_underlying(item.itemId));
    return result;
}

static void proprietor(EngineController &game) {
    if (currentHouseNpc != -1)
        return;
    const auto found = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
    ASSERT_NE(found, houseNpcs.end());
    game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
    game.tick();
}

static void enterIndoor(EngineController &game, int expectedHouse) {
    // QBit23 is a declared admission prerequisite, never earned quest or drained-lair journey credit.
    game.goToGame();
    pParty->_questBits.set(static_cast<QuestBit>(23));
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), {-4458, -1472, -3007}, 180);
    game.goToGame();
    pParty->_questBits.set(static_cast<QuestBit>(23), expectedHouse == 145);
    game.tick();
    const auto entered = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse &&
            std::to_underlying(window_SpeakInHouse->houseId()) == expectedHouse;
    };
    for (size_t faceId = 0; faceId < pIndoor->faces.size() && !entered(); ++faceId) {
        const auto &face = pIndoor->faces[faceId];
        if (face.eventId != 478 || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            !engine->_localEventMap.isInteractive(face.eventId) || face.facePlane.normal.xy().length() < 0.5f)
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
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (entered())
                    break;
                game.goToGame();
                try {
                    game.pointMouseAtFace(static_cast<int>(faceId));
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // Try the other bounded native side or pitch when this face is occluded.
                }
                if (entered())
                    break;
                game.goToGame();
            }
            if (entered())
                break;
        }
    }
    ASSERT_TRUE(entered()) << "Original indoor event478 did not admit house " << expectedHouse;
    if (expectedHouse == 145)
        ASSERT_NO_FATAL_FAILURE(proprietor(game));
}

template<class T>
static void onlyBeforeOrAfter(const TestTape<T> &observed, size_t start, const T &before, const T &after) {
    for (size_t frame = start; frame < observed.size(); ++frame)
        EXPECT_TRUE(observed[frame] == before || observed[frame] == after) << frame;
    EXPECT_EQ(observed.back(), after);
}

static void expectRefill(const Stock &before, const Stock &after, int row, int limit, Time now) {
    EXPECT_EQ(after.deadlines[row], (now + Duration::fromDays(28)).ticks());
    for (int other = 0; other < 34; ++other) {
        if (other != row) {
            EXPECT_EQ(after.rows[other], before.rows[other]) << other;
            EXPECT_EQ(after.deadlines[other], before.deadlines[other]) << other;
            continue;
        }
        ASSERT_EQ(after.rows[row].size(), 144 * MM8ItemRecord::byteSize);
        ASSERT_EQ(before.rows[row].size(), after.rows[row].size());
        for (int item = 0; item < 144; ++item) {
            const size_t offset = item * MM8ItemRecord::byteSize;
            const auto *raw = reinterpret_cast<const unsigned char *>(after.rows[row].data() + offset);
            const uint32_t number = raw[0] | raw[1] << 8 | raw[2] << 16 | raw[3] << 24;
            const int first = 400 + 11 * (item / 12);
            EXPECT_GE(number, first) << item;
            EXPECT_LT(number, first + limit) << item;
            std::string expected(MM8ItemRecord::byteSize, '\0');
            for (int byte = 0; byte < 4; ++byte)
                expected[byte] = static_cast<char>(number >> (8 * byte));
            expected[20] = 1; // Native identified flag, every other generated field starts reset.
            expected[25] = before.rows[row][offset + 25];
            expected[27] = before.rows[row][offset + 27];
            EXPECT_EQ(after.rows[row].substr(offset, MM8ItemRecord::byteSize), expected) << item;
        }
    }
}

} // namespace guild_journey_test

GAME_TEST(MM8GuildJourney, RemainingNativeProviderGateShelvesPurchasesAndRefillWithoutMembership) {
    using guild_journey_test::enterIndoor;
    using guild_journey_test::expectRefill;
    using guild_journey_test::itemBytes;
    using guild_journey_test::menu;
    using guild_journey_test::onlyBeforeOrAfter;
    using guild_journey_test::retainedOwners;
    using guild_journey_test::shelf;
    using guild_journey_test::stock;
    createClassProfileHero(game);
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(noDamage);
        engine->config->debug.NoActors.setValue(noActors);
    });
    engine->config->debug.NoDamage.setValue(true); // Declared protection during remote original-door placement.
    engine->config->debug.NoActors.setValue(true);
    const auto backing = retainMM8NewSessionBacking(*pParty);
    auto owners = tapes.custom([&] { return retainedOwners(backing); });
    auto banks = tapes.custom(stock);
    auto menus = tapes.custom(menu);
    auto shelves = tapes.custom(shelf);
    auto purse = tapes.gold();
    auto cursor = tapes.custom([] { return itemBytes(pParty->pPickedItem); });
    auto artifacts = tapes.custom([] { return pParty->mm8GeneratedArtifacts; });
    auto order = tapes.custom([] {
        std::vector<size_t> result;
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            result.push_back(pParty->pCharacters.rosterIdAt(slot));
        return result;
    });
    pParty->SetGold(100000);
    pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    test.startTaping();
    game.tick();
    const auto cursorBefore = cursor.back();
    const auto artifactsBefore = artifacts.back();
    const auto orderBefore = order.back();
    const auto gateOwners = owners.back();
    const auto gateBanks = banks.back();
    const auto gateGold = purse.back();
    const size_t gateStart = owners.size();
    const size_t gateStockStart = banks.size();
    const size_t gateGoldStart = purse.size();
    ASSERT_NO_FATAL_FAILURE(enterIndoor(game, 405));
    onlyBeforeOrAfter(owners, gateStart, gateOwners, gateOwners);
    onlyBeforeOrAfter(banks, gateStockStart, gateBanks, gateBanks);
    onlyBeforeOrAfter(purse, gateGoldStart, gateGold, gateGold);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(23)]);
    EXPECT_FALSE(isMagicGuild(window_SpeakInHouse->houseId()));
    game.goToGame();

    struct Provider {
        int house;
        int limit;
        Class eligibleClass;
        int priceMultiplier;
        int skillFee;
        Skill skill;
        DialogueId learn;
        std::vector<DialogueId> shelves;
        std::vector<DialogueId> skills;
    };
    const std::array<Provider, 1> providers = {{
        {145, 7, CLASS_MM8_PRIEST_OF_LIGHT, 4, 1000, SKILL_BODY, DIALOGUE_LEARN_BODY,
            {DIALOGUE_GUILD_BUY_BODY_BOOKS, DIALOGUE_GUILD_BUY_MIND_BOOKS, DIALOGUE_GUILD_BUY_SPIRIT_BOOKS},
            {DIALOGUE_LEARN_BODY, DIALOGUE_LEARN_MIND, DIALOGUE_LEARN_SPIRIT, DIALOGUE_LEARN_MEDITATION}},
    }};
    for (const auto &provider : providers) {
        SCOPED_TRACE(provider.house);
        auto &hero = pParty->pCharacters[0];
        // Declared legal class/unknown skill prerequisites, with no promotion or learning credit for these writes.
        hero.classType = provider.eligibleClass;
        hero.setSkillValue(provider.skill, CombinedSkillValue());
        game.tick();
        const auto entryOwners = owners.back();
        const auto entryGold = purse.back();
        const size_t entryOwnerStart = owners.size();
        const size_t entryGoldStart = purse.size();
        ASSERT_NO_FATAL_FAILURE(enterIndoor(game, 145));
        ASSERT_TRUE(pParty->hasActiveCharacter());
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), 0u);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_EQ(std::to_underlying(window_SpeakInHouse->houseId()), provider.house);
        onlyBeforeOrAfter(owners, entryOwnerStart, entryOwners, entryOwners);
        onlyBeforeOrAfter(purse, entryGoldStart, entryGold, entryGold);
        std::vector<int> expectedMenu = {provider.house, std::to_underlying(DIALOGUE_MAIN)};
        for (auto option : provider.shelves)
            expectedMenu.push_back(std::to_underlying(option));
        expectedMenu.push_back(std::to_underlying(DIALOGUE_LEARN_SKILLS));
        EXPECT_EQ(menus.back(), expectedMenu);
        for (auto option : provider.shelves) {
            ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, option));
            const auto shown = shelves.back();
            ASSERT_EQ(shown.size(), 14u);
            const int school = std::to_underlying(option) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS);
            EXPECT_EQ(shown[0], provider.house);
            EXPECT_EQ(shown[1], school);
            for (size_t slot = 2; slot < shown.size(); ++slot) {
                EXPECT_GE(shown[slot], 400 + 11 * school) << slot;
                EXPECT_LT(shown[slot], 400 + 11 * school + provider.limit) << slot;
            }
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        onlyBeforeOrAfter(owners, entryOwnerStart, entryOwners, entryOwners);
        onlyBeforeOrAfter(purse, entryGoldStart, entryGold, entryGold);
        ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, provider.shelves.front()));
        const int row = provider.house - 139;
        const int school = std::to_underlying(provider.shelves.front()) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS);
        const Item offered = pParty->mm8SpellBooksInGuilds[row][school][0];
        const int rank = std::to_underlying(offered.itemId) - 400 - 11 * school;
        constexpr std::array<int, 11> bookValues = {100, 200, 300, 400, 500, 750, 1000, 1500, 2000, 3000, 5000};
        ASSERT_GE(rank, 0);
        ASSERT_LT(rank, provider.limit);
        const int price = bookValues[rank] * provider.priceMultiplier;
        Character expectedHero = hero;
        Item bought = offered;
        bought.SetIdentified();
        const auto position = expectedHero.inventory.findSpace(bought);
        ASSERT_TRUE(position);
        expectedHero.inventory.add(*position, bought);
        const auto boughtOwners = retainedOwners(backing, &expectedHero);
        const auto beforeBuy = owners.back();
        const auto beforeStock = banks.back();
        auto boughtStock = beforeStock;
        const size_t offset = 12 * school * MM8ItemRecord::byteSize;
        std::string empty(MM8ItemRecord::byteSize, '\0');
        empty[25] = boughtStock.rows[row][offset + 25];
        empty[27] = boughtStock.rows[row][offset + 27];
        boughtStock.rows[row].replace(offset, MM8ItemRecord::byteSize, empty);
        const auto beforeGold = purse.back();
        const size_t ownerStart = owners.size();
        const size_t stockStart = banks.size();
        const size_t goldStart = purse.size();
        ASSERT_NO_FATAL_FAILURE(clickFirstBook(game, offered));
        onlyBeforeOrAfter(owners, ownerStart, beforeBuy, boughtOwners);
        onlyBeforeOrAfter(banks, stockStart, beforeStock, boughtStock);
        onlyBeforeOrAfter(purse, goldStart, beforeGold, beforeGold - price);

        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, DIALOGUE_LEARN_SKILLS));
        std::vector<int> expectedSkills = {provider.house, std::to_underlying(DIALOGUE_LEARN_SKILLS)};
        for (auto option : provider.skills)
            expectedSkills.push_back(std::to_underlying(option));
        EXPECT_EQ(menus.back(), expectedSkills);
        const auto beforeLearn = owners.back();
        const auto beforeLearnGold = purse.back();
        const auto beforeLearnStock = banks.back();
        expectedHero = hero;
        expectedHero.setSkillValue(provider.skill, CombinedSkillValue::novice());
        const auto learnedOwners = retainedOwners(backing, &expectedHero);
        const size_t learnStart = owners.size();
        const size_t learnGoldStart = purse.size();
        const size_t learnStockStart = banks.size();
        ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, provider.learn));
        onlyBeforeOrAfter(owners, learnStart, beforeLearn, learnedOwners);
        onlyBeforeOrAfter(purse, learnGoldStart, beforeLearnGold, beforeLearnGold - provider.skillFee);
        onlyBeforeOrAfter(banks, learnStockStart, beforeLearnStock, beforeLearnStock);
        // The equality and expiry are declared boundary prerequisites. The actual shelf option must consume them.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_MAIN);
        pParty->mm8GuildNextRefreshTime[static_cast<HouseId>(provider.house)] = pParty->GetPlayingTime();
        game.tick();
        const auto equalStock = banks.back();
        const auto equalOwners = owners.back();
        const auto equalGold = purse.back();
        const size_t equalOwnerStart = owners.size();
        const size_t equalGoldStart = purse.size();
        const size_t equalStockStart = banks.size();
        ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, provider.shelves.front()));
        onlyBeforeOrAfter(banks, equalStockStart, equalStock, equalStock);
        onlyBeforeOrAfter(owners, equalOwnerStart, equalOwners, equalOwners);
        onlyBeforeOrAfter(purse, equalGoldStart, equalGold, equalGold);
        ASSERT_EQ(shelves.back()[2], 0);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        pParty->mm8GuildNextRefreshTime[static_cast<HouseId>(provider.house)] = pParty->GetPlayingTime() - 1_ticks;
        game.tick();
        const auto expiredStock = banks.back();
        const Time refreshAt = pParty->GetPlayingTime();
        const size_t expiredOwnerStart = owners.size();
        const size_t expiredGoldStart = purse.size();
        ASSERT_NO_FATAL_FAILURE(pressGuildOption(game, provider.shelves.front()));
        expectRefill(expiredStock, banks.back(), row, provider.limit, refreshAt);
        onlyBeforeOrAfter(owners, expiredOwnerStart, equalOwners, equalOwners);
        onlyBeforeOrAfter(purse, expiredGoldStart, equalGold, equalGold);
        game.goToGame();
    }
    for (const auto &value : cursor)
        EXPECT_EQ(value, cursorBefore);
    for (const auto &value : artifacts)
        EXPECT_EQ(value, artifactsBefore);
    for (const auto &value : order)
        EXPECT_EQ(value, orderBefore);
}
