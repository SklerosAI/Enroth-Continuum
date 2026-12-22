#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8PartyItemStores.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/HouseTable.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIRest.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Media/MediaPlayer.h"

namespace regional_test {

using Capture = std::function<void(const char *)>;
constexpr HouseId temple = static_cast<HouseId>(74);
constexpr HouseId bank = static_cast<HouseId>(128);
constexpr HouseId tavern = static_cast<HouseId>(107);
constexpr HouseId weaponShop = static_cast<HouseId>(1);

static void proprietor(EngineController &game) {
    if (currentHouseNpc == -1) {
        const auto found = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(found, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static void walk(EngineController &game, std::initializer_list<Vec2f> points) {
    for (Vec2f point : points)
        ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, point));
}

struct ShopReceipt {
    int64_t deadline = 0;
    std::array<std::string, 12> normal;
    std::array<std::string, 12> special;
    bool operator==(const ShopReceipt &) const = default;
};

static std::string itemBytes(const Item &item) {
    const auto record = captureMM8WorldItem(item, mm8::liveInventoryContext());
    return {reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size()};
}

static ShopReceipt liveShop() {
    ShopReceipt result;
    result.deadline = pParty->PartyTimes.shopNextRefreshTime[weaponShop].ticks();
    for (int slot = 0; slot < 12; ++slot) {
        result.normal[slot] = itemBytes(pParty->standartItemsInShops[weaponShop][slot]);
        result.special[slot] = itemBytes(pParty->specialItemsInShops[weaponShop][slot]);
    }
    return result;
}

static ShopReceipt savedShop(const MM8StagedSession &session) {
    auto fields = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(MM8PartyRecord(session.originalPacket().read("party.bin")), fields.get());
    ShopReceipt result;
    result.deadline = fields->shopRefreshTicks[1];
    for (int slot = 0; slot < 12; ++slot) {
        const auto a = fields->normal[1][slot].bytes();
        const auto b = fields->special[1][slot].bytes();
        result.normal[slot] = {reinterpret_cast<const char *>(a.data()), a.size()};
        result.special[slot] = {reinterpret_cast<const char *>(b.data()), b.size()};
    }
    return result;
}

static ShopReceipt toTemple(EngineController &game) {
    journey_test::phase("regional-browse-weapon1");
    walk(game, {{9470, 6240}, {6000, 6240}, {5800, 7600}, {6604, 7864}});
    journey_test::enterHouse(game, weaponShop);
    proprietor(game);
    journey_test::topic(game, DIALOGUE_SHOP_BUY_STANDARD);
    ASSERT_GT(pParty->PartyTimes.shopNextRefreshTime[weaponShop], pParty->GetPlayingTime());
    EXPECT_TRUE(std::ranges::any_of(pParty->standartItemsInShops[weaponShop], [](const Item &item) { return item.itemId != ITEM_NULL; }));
    const ShopReceipt stock = liveShop();
    journey_test::closeToGame(game);
    journey_test::phase("regional-walk-temple74");
    walk(game, {{5800, 7600}, {5800, 8800}, {8400, 9450}, {8700, 9450}, {9050, 9450}, {9350, 9450}});
    journey_test::enterHouse(game, temple);
    proprietor(game);
    return stock;
}

static void toBankFromTemple(EngineController &game) {
    journey_test::phase("regional-walk-bank128");
    walk(game, {{9050, 9450}, {8700, 9450}, {8400, 9450}, {8000, 10300}, {6400, 10300},
        {5888, 12032}, {4352, 12544}, {4384, 13788}});
    journey_test::enterHouse(game, bank);
    proprietor(game);
}

static void toTavernFromBank(EngineController &game) {
    journey_test::phase("regional-walk-tavern107");
    walk(game, {{4352, 13056}, {2816, 13056}, {2816, 11520}, {2628, 11264}});
    journey_test::enterHouse(game, tavern);
    proprietor(game);
}

static void toBankFromTavern(EngineController &game) {
    journey_test::phase("regional-return-bank128");
    walk(game, {{2816, 11520}, {2816, 13056}, {4352, 13056}, {4384, 13788}});
    journey_test::enterHouse(game, bank);
    proprietor(game);
}

static void transfer(EngineController &game, DialogueId option, std::string_view digits) {
    journey_test::topic(game, option);
    for (char digit : digits) {
        ASSERT_GE(digit, '0');
        ASSERT_LE(digit, '9');
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_0) + digit - '0'));
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(3);
}

static int roomQuote() {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto found = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    ASSERT_NE(found, pDialogueWindow->vButtons.end());
    const std::string &label = (*found)->label;
    const auto first = std::ranges::find_if(label, [](char c) { return c >= '0' && c <= '9'; });
    ASSERT_NE(first, label.end());
    int quote = 0;
    const auto parsed = std::from_chars(&*first, label.data() + label.size(), quote);
    ASSERT_EQ(parsed.ec, std::errc());
    ASSERT_GT(quote, 0);
    return quote;
}

static int nativeRoomPrice(const Character &customer) {
    // Same independently audited native truncation/order used by the existing MM8 tavern contract witnesses.
    const float multiplier = houseTable[tavern].fPriceMultiplier;
    const float square = multiplier * multiplier;
    const int base = static_cast<int>(static_cast<double>(square) * 0.1f);
    return std::max(1, std::max(PriceCalculator::applyMerchantDiscount(&customer, base), base / 3));
}

static void waitOneHour(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    const Time before = pParty->GetPlayingTime();
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    EXPECT_EQ(pParty->GetPlayingTime() + remainingRestTime, before + Duration::fromHours(1));
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    journey_test::closeToGame(game);
    EXPECT_GE(pParty->GetPlayingTime(), before + Duration::fromHours(1));
}

static void services(EngineController &game, const Capture &capture = {}, ShopReceipt *retainedStock = nullptr) {
    const int deaths = pParty->uNumDeaths;
    const ShopReceipt stock = toTemple(game);
    if (retainedStock)
        *retainedStock = stock;
    const int64_t templeGold = pParty->GetGold();
    const int reputation = currentLocationInfo().reputation;
    const int price = houseTable[temple].fPriceMultiplier;
    const Time donationTime = pParty->GetPlayingTime();
    const int weekday = pParty->uCurrentDayOfMonth % 7;
    ASSERT_GT(price, 0);
    ASSERT_GE(templeGold, price + 10);
    if (capture)
        capture("temple-offer");
    journey_test::topic(game, DIALOGUE_TEMPLE_DONATE);
    game.tick(2);
    EXPECT_EQ(pParty->GetGold(), templeGold - price);
    EXPECT_EQ(currentLocationInfo().reputation, reputation > -5 ? reputation - 1 : reputation);
    EXPECT_EQ(pParty->GetPlayingTime(), donationTime);
    // Existing temple contracts establish weekday0's first-donation gift at every native MM8 temple.
    // Observe source metadata without expanding the separate general Hour of Power caster/power claim.
    constexpr std::array<PartyBuff, 4> giftBuffs = {PARTY_BUFF_HASTE, PARTY_BUFF_HEROISM, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN};
    for (PartyBuff slot : giftBuffs) {
        const auto &buff = pParty->pPartyBuffs[slot];
        if (weekday == 0)
            EXPECT_TRUE(buff.Active());
        ::testing::Test::RecordProperty(fmt::format("donation_buff_{}", std::to_underlying(slot)),
            fmt::format("{}:{}:{}:{}:{}:{}", buff.expireTime.ticks(), buff.power, std::to_underlying(buff.skillMastery),
                buff.overlayId, buff.caster, buff.isGM));
    }
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        const auto &buff = pParty->pCharacters[active].pCharacterBuffs[CHARACTER_BUFF_BLESS];
        ::testing::Test::RecordProperty(fmt::format("donation_bless_roster_{}", pParty->pCharacters.rosterIdAt(active)),
            fmt::format("{}:{}:{}:{}:{}:{}", buff.expireTime.ticks(), buff.power, std::to_underlying(buff.skillMastery),
                buff.overlayId, buff.caster, buff.isGM));
    }
    if (capture)
        capture("temple-donated");
    journey_test::closeToGame(game);

    toBankFromTemple(game);
    const int64_t purse = pParty->GetGold();
    ASSERT_EQ(pParty->GetBankGold(), 0);
    ASSERT_GE(purse, 10);
    if (capture)
        capture("bank-offer");
    transfer(game, DIALOGUE_BANK_PUT_GOLD, "10");
    EXPECT_EQ(pParty->GetGold(), purse - 10);
    EXPECT_EQ(pParty->GetBankGold(), 10);
    if (capture)
        capture("bank-deposited");
    journey_test::closeToGame(game);

    toTavernFromBank(game);
    const int64_t roomGold = pParty->GetGold();
    const int food = pParty->GetFood();
    const Time before = pParty->GetPlayingTime();
    const auto civil = before.toCivilTime();
    const int quote = roomQuote();
    ASSERT_EQ(quote, nativeRoomPrice(pParty->activeCharacter()));
    ASSERT_GE(roomGold, quote);
    if (capture)
        capture("room-offer");
    journey_test::topic(game, DIALOGUE_TAVERN_REST);
    for (int frame = 0; frame < 8 && current_screen_type != SCREEN_REST; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    ASSERT_EQ(currentRestType, REST_HEAL);
    EXPECT_EQ(foodRequiredToRest, 0);
    EXPECT_EQ(pParty->GetGold(), roomGold - quote);
    const Time planned = pParty->GetPlayingTime() + remainingRestTime;
    EXPECT_EQ(planned.toCivilTime().hour, 6);
    EXPECT_EQ(planned.toCivilTime().minute, 0);
    EXPECT_EQ(planned.toDays(), before.toDays() + (civil.hour >= 5));
    if (capture)
        capture("room-resting");
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    EXPECT_EQ(pParty->GetPlayingTime(), planned);
    for (const Character &member : pParty->pCharacters) {
        EXPECT_EQ(member.health, member.GetMaxHealth());
        EXPECT_EQ(member.mana, member.GetMaxMana());
    }

    EXPECT_EQ(pParty->GetFood(), food);
    EXPECT_EQ(pParty->GetGold(), roomGold - quote);
    if (capture)
        capture("room-morning");
    journey_test::closeToGame(game);
    // The next reader visits the bank at its legal morning opening. A genuine Wait advances the retained clock.
    if (pParty->GetPlayingTime().toCivilTime().hour < 7)
        waitOneHour(game);
    ASSERT_GE(pParty->GetPlayingTime().toCivilTime().hour, 7);
    for (PartyBuff slot : giftBuffs)
        EXPECT_FALSE(pParty->pPartyBuffs[slot].Active());
    for (const Character &member : pParty->pCharacters)
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
    ASSERT_GT(stock.deadline, pParty->GetPlayingTime().ticks());
    EXPECT_EQ(liveShop(), stock);
    ASSERT_EQ(pParty->uNumDeaths, deaths);
}

static void expectCoreOwners(const Party &actual, const Party &expected) {
    ASSERT_EQ(actual.pCharacters.size(), expected.pCharacters.size());
    ASSERT_EQ(actual.pCharacters.size(), 2);
    ASSERT_EQ(actual.pCharacters.rosterSize(), expected.pCharacters.rosterSize());
    EXPECT_EQ(actual._questBits, expected._questBits);
    EXPECT_EQ(actual.uNumDeaths, expected.uNumDeaths);
    for (size_t active = 0; active < actual.pCharacters.size(); ++active)
        EXPECT_EQ(actual.pCharacters.rosterIdAt(active), expected.pCharacters.rosterIdAt(active));
    for (size_t roster = 0; roster < actual.pCharacters.rosterSize(); ++roster) {
        SCOPED_TRACE(roster);
        const Character &a = actual.pCharacters.rosterAt(roster);
        const Character &b = expected.pCharacters.rosterAt(roster);
        EXPECT_EQ(actual.pCharacters.mm8BindingForRoster(roster).instanceId, expected.pCharacters.mm8BindingForRoster(roster).instanceId);
        EXPECT_EQ(a.name, b.name);
        EXPECT_EQ(a.classType, b.classType);
        EXPECT_EQ(a.uLevel, b.uLevel);
        EXPECT_EQ(a.experience, b.experience);
        EXPECT_EQ(a._stats, b._stats);
        EXPECT_EQ(a.uCurrentFace, b.uCurrentFace);
        EXPECT_EQ(a.uVoiceID, b.uVoiceID);
        EXPECT_EQ(journey_test::inventoryReceipt(a), journey_test::inventoryReceipt(b));
        for (int native = 0; native < mm8::kSkillCount; ++native)
            EXPECT_EQ(a.getSkillValue(*mm8::engineSkill(native)), b.getSkillValue(*mm8::engineSkill(native)));
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                EXPECT_EQ(a.knowsSpell(*spell), b.knowsSpell(*spell));
    }
}

static void expectNativeStores(const MM8StagedSession &actual, const MM8StagedSession &baseline) {
    auto a = std::make_unique<MM8PartyItemStores>();
    auto b = std::make_unique<MM8PartyItemStores>();
    readMM8PartyItemStores(MM8PartyRecord(actual.originalPacket().read("party.bin")), a.get());
    readMM8PartyItemStores(MM8PartyRecord(baseline.originalPacket().read("party.bin")), b.get());
    EXPECT_EQ(a->shopRefreshTicks[1], b->shopRefreshTicks[1]);
    for (int slot = 0; slot < 12; ++slot) {
        EXPECT_TRUE(std::ranges::equal(a->normal[1][slot].bytes(), b->normal[1][slot].bytes()));
        EXPECT_TRUE(std::ranges::equal(a->special[1][slot].bytes(), b->special[1][slot].bytes()));
    }
    // This regional leg stays outdoors on one map. Every other retained map blob remains fully opaque and exact.
    for (const auto &[name, bytes] : baseline.mapDeltas()) {
        if (name == "out01.ddm")
            continue;
        ASSERT_TRUE(actual.mapDeltas().contains(name));
        EXPECT_EQ(actual.mapDeltas().at(name).str(), bytes.str());
    }
}

static void expectRegional(const MM8StagedSession &regional, const MM8StagedSession &p1) {
    ASSERT_NO_FATAL_FAILURE(expectCoreOwners(regional.party(), p1.party()));
    EXPECT_EQ(regional.party().GetBankGold(), 10);
    EXPECT_EQ(regional.party().GetFood(), p1.party().GetFood());
    const int donation = houseTable[temple].fPriceMultiplier;
    const int room = nativeRoomPrice(regional.party().pCharacters[1]);
    EXPECT_EQ(regional.party().GetGold(), p1.party().GetGold() - donation - 10 - room);
    EXPECT_GT(regional.party().playing_time, p1.party().playing_time);
    EXPECT_GE(regional.party().playing_time.toCivilTime().hour, 7);
    ASSERT_NE(regional.outdoorDelta(), nullptr);
    ASSERT_NE(p1.outdoorDelta(), nullptr);
    const auto &a = regional.outdoorDelta()->header.info;
    const auto &b = p1.outdoorDelta()->header.info;
    EXPECT_EQ(a.reputation, b.reputation > -5 ? b.reputation - 1 : b.reputation);
    EXPECT_EQ(a.lastRespawnDay, b.lastRespawnDay);
    EXPECT_EQ(a.respawnCount, b.respawnCount);
}

static void overwritePrimary(EngineController &game) {
    journey_test::tap(game, PlatformKey::KEY_ESCAPE, 2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

} // namespace regional_test

GAME_TEST(MM8RegionalJourneyProfile, DISABLED_BeginRegional) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    const auto originalPrimary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto originalQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto p1 = journey_test::saved("quicksave0.mm8");
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*p1));
    ASSERT_EQ(pParty->GetBankGold(), 0);
    ASSERT_EQ(pParty->uNumDeaths, 0);
    // P1 leaves its Cleric active after First Aid. Keep this ordinary active selection for service pricing.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1)
        journey_test::tap(game, PlatformKey::KEY_DIGIT_2);
    regional_test::ShopReceipt stock;
    ASSERT_NO_FATAL_FAILURE(regional_test::services(game, {}, &stock));
    ASSERT_EQ(pParty->uNumDeaths, 0);
    ASSERT_NO_FATAL_FAILURE(regional_test::overwritePrimary(game));
    const auto regional = journey_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*regional));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectRegional(*regional, *p1));
    EXPECT_EQ(regional_test::savedShop(*regional), stock);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), originalPrimary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), originalQuick.str());
}

GAME_TEST(MM8RegionalJourneyProfile, DISABLED_ContinueRegional) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backupBytes = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto oldQuickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto regional = journey_test::saved("save000.mm8");
    const auto p1 = journey_test::saved("quicksave0.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*regional));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectRegional(*regional, *p1));
    ASSERT_NO_FATAL_FAILURE(regional_test::toBankFromTavern(game));
    const int64_t gold = pParty->GetGold();
    ASSERT_EQ(pParty->GetBankGold(), 10);
    ASSERT_NO_FATAL_FAILURE(regional_test::transfer(game, DIALOGUE_BANK_GET_GOLD, "1"));
    EXPECT_EQ(pParty->GetGold(), gold + 1);
    EXPECT_EQ(pParty->GetBankGold(), 9);
    journey_test::closeToGame(game);
    game.tick(8);
    ASSERT_EQ(pParty->uNumDeaths, regional->party().uNumDeaths);
    // The profile's config carries the quicksave cursor over from earlier processes.
    engine->config->gameplay.QuickSavesCount.setValue(4); // F5 cycles 4 to 0 and overwrites quicksave0.
    journey_test::tap(game, PlatformKey::KEY_F5);
    game.tick(16);
    ASSERT_EQ(engine->config->gameplay.QuickSavesCount.value(), 0);
    const auto quick = journey_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectCoreOwners(quick->party(), regional->party()));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectNativeStores(*quick, *regional));
    EXPECT_EQ(quick->party().GetGold(), regional->party().GetGold() + 1);
    EXPECT_EQ(quick->party().GetBankGold(), 9);
    EXPECT_GE(quick->party().playing_time, regional->party().playing_time);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backupBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8.bak").str(), oldQuickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8RegionalJourneyProfile, DISABLED_VerifyRegional) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    constexpr std::array<std::string_view, 4> names = {"save000.mm8", "save000.mm8.bak", "quicksave0.mm8", "quicksave0.mm8.bak"};
    std::vector<Blob> before;
    for (std::string_view name : names)
        before.push_back(Blob::copy(ufs->read(fmt::format("saves/{}", name))));
    const auto regional = journey_test::saved("save000.mm8");
    const auto quick = journey_test::saved("quicksave0.mm8");
    const MM8StagedSession p1(before[3], engine->_mm8SessionResources->view());
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*regional));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectRegional(*regional, p1));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectCoreOwners(quick->party(), regional->party()));
    ASSERT_NO_FATAL_FAILURE(regional_test::expectNativeStores(*quick, *regional));
    EXPECT_EQ(quick->party().GetGold(), regional->party().GetGold() + 1);
    EXPECT_EQ(quick->party().GetBankGold(), 9);
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    for (size_t index = 0; index < names.size(); ++index)
        EXPECT_EQ(ufs->read(fmt::format("saves/{}", names[index])).str(), before[index].str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8RegionalJourneyProfile, DISABLED_CaptureRegionalServices) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_REGIONAL_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true, journey_test::startToPortal451));
    ASSERT_NO_FATAL_FAILURE(journey_test::attackAuthoredHostile(game, test, tapes, charTapes));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkRoute(game, journey_test::portal452ToStart));
    ASSERT_NO_FATAL_FAILURE(journey_test::sellStartingSpare(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::recruit(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::castClericSpell(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true, journey_test::clericToPortal451));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1)
        journey_test::tap(game, PlatformKey::KEY_DIGIT_2);
    engine->config->debug.NoVideo.setValue(false); // Hidden presentation captures opt in to real room movies.
    ASSERT_NO_FATAL_FAILURE(regional_test::services(game, [&](const char *suffix) {
        const std::string path = fmt::format("{}-{}.png", stem, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        if (current_screen_type == SCREEN_HOUSE)
            ASSERT_NE(pMovie_Track, nullptr);
        const auto frame = drawOffscreenGameFrame(game, true);
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        writeOffscreenCapture(path.c_str(), frame);
    }));
}
