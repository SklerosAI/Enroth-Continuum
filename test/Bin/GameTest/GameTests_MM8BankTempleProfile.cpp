#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIRest.h"

#include "Utility/Exception.h"

static constexpr HouseId ravenshoreBank = static_cast<HouseId>(129);
static constexpr int purse = 200;
static constexpr int deposit = 100;
static constexpr int sanctumPrice = 25; // The Sanctum's donation price in 2DEvents.txt.

/** Native party buff slots of Haste, Heroism, Shield and Stone Skin, the party buffs Hour of Power casts. */
static constexpr std::array<int, 4> hourOfPowerSlots = {8, 9, 14, 15};
static constexpr std::array<PartyBuff, 4> hourOfPowerBuffs = {PARTY_BUFF_HASTE, PARTY_BUFF_HEROISM, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN};
static constexpr int blessSlot = 1; // Native personal buff slot of Bless.

/** The bank, temple and Hour of Power fields of one save, or of the live party, in native form. */
struct ServiceReceipt {
    int64_t time = 0;
    std::string map;
    uint64_t gold = 0;
    uint64_t bank = 0;
    int32_t reputation = 0; // Of the current map.
    std::array<MM8PartyBuff, 4> hourOfPower = {}; // In `hourOfPowerSlots` order.
    std::vector<MM8CharacterBuff> bless; // One per occupied member.
};

static void expectServices(const ServiceReceipt &actual, const ServiceReceipt &expected) {
    // Every field but the clock matches.
    EXPECT_EQ(actual.map, expected.map);
    EXPECT_EQ(actual.gold, expected.gold);
    EXPECT_EQ(actual.bank, expected.bank);
    EXPECT_EQ(actual.reputation, expected.reputation);
    for (size_t i = 0; i < hourOfPowerSlots.size(); ++i) {
        SCOPED_TRACE(hourOfPowerSlots[i]);
        EXPECT_EQ(actual.hourOfPower[i].expireTimeTicks, expected.hourOfPower[i].expireTimeTicks);
        EXPECT_EQ(actual.hourOfPower[i], expected.hourOfPower[i]);
    }
    ASSERT_EQ(actual.bless.size(), expected.bless.size());
    for (size_t i = 0; i < actual.bless.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(actual.bless[i].expireTimeTicks, expected.bless[i].expireTimeTicks);
        EXPECT_EQ(actual.bless[i], expected.bless[i]);
    }
}

static ServiceReceipt savedReceipt(std::string_view name) {
    // Reads the fields back through the party record and current map delta owners of `saves/name`.
    const MM8StagedSession staged(ufs->read(fmt::format("saves/{}", name)), engine->_mm8SessionResources->view());
    if (staged.indoors() || !staged.outdoorDelta())
        throw Exception("Bank and temple proof requires an outdoor save");
    const MM8PartyRecord record(staged.originalPacket().read("party.bin"));
    const MM8PartyGlobals globals = readMM8PartyGlobals(record);
    const MM8PartyBuffs buffs = readMM8PartyBuffs(record);
    ServiceReceipt result;
    result.time = staged.header().playingTimeTicks();
    result.map = std::string(staged.header().mapName());
    result.gold = globals.gold;
    result.bank = globals.bankGold;
    result.reputation = staged.outdoorDelta()->header.info.reputation;
    for (size_t i = 0; i < hourOfPowerSlots.size(); ++i)
        result.hourOfPower[i] = buffs.buffs[hourOfPowerSlots[i]];
    for (int member : record.activeRosterIndexes())
        result.bless.push_back(readMM8CharacterBuffs(record.character(member)).buffs[blessSlot]);
    return result;
}

static ServiceReceipt liveReceipt() {
    ServiceReceipt result;
    result.time = pParty->GetPlayingTime().ticks();
    result.map = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    result.gold = pParty->GetGold();
    result.bank = pParty->GetBankGold();
    result.reputation = currentLocationInfo().reputation;
    for (size_t i = 0; i < hourOfPowerBuffs.size(); ++i) {
        const SpellBuff &buff = pParty->pPartyBuffs[hourOfPowerBuffs[i]];
        result.hourOfPower[i] = {buff.expireTime.ticks(), buff.power, static_cast<uint64_t>(std::to_underlying(buff.skillMastery)),
            buff.overlayId, static_cast<uint64_t>(buff.caster + 1), buff.isGM}; // Native caster 0 is the runtime's -1.
    }
    for (const Character &member : pParty->pCharacters)
        result.bless.push_back(captureMM8CharacterBuffs(member).buffs[blessSlot]);
    return result;
}

static int weekday(int64_t ticks) {
    return Time::fromTicks(ticks).toDays() % 7;
}

static Duration hourOfPowerDuration(int level) {
    return Duration::fromMinutes(1 + 60 * level); // Master Hour of Power's Bless, Heroism, Shield and Stone Skin.
}

static Duration hourOfPowerHaste(int level) {
    return Duration::fromHours(1) + Duration::fromMinutes(12 * level);
}

static int donated(int reputation, int donations) {
    // Each donation lowers the local reputation by one, but not below -5.
    for (int i = 0; i < donations; ++i)
        if (reputation > -5)
            reputation--;
    return reputation;
}

static ServiceReceipt writerContract(const ServiceReceipt &start, Time cast) {
    // The deposit and three Sanctum donations, the second of which casts Master Hour of Power at `cast`.
    const int level = weekday(start.time) + 1;
    const int64_t expiry = (cast + hourOfPowerDuration(level)).ticks();
    const uint64_t power = level + 5;
    const uint64_t master = std::to_underlying(MASTERY_MASTER);
    // This profile's selected donor is the sole native hero, retained roster0: queued source overlay1, caster byte0.
    ServiceReceipt result = start;
    result.gold = start.gold - deposit - 3 * sanctumPrice;
    result.bank = start.bank + deposit;
    result.reputation = donated(start.reputation, 3);
    result.hourOfPower = {
        MM8PartyBuff{(cast + hourOfPowerHaste(level)).ticks(), power, master, 1, 0, 0},
        MM8PartyBuff{expiry, power, master, 1, 0, 0},
        MM8PartyBuff{expiry, 0, master, 1, 0, 0},
        MM8PartyBuff{expiry, power, master, 1, 0, 0},
    };
    for (MM8CharacterBuff &bless : result.bless)
        bless = MM8CharacterBuff{expiry, static_cast<uint16_t>(power), static_cast<uint16_t>(master), 0, 0, 0};
    return result;
}

static ServiceReceipt continuedContract(const ServiceReceipt &written) {
    // One more donation, which casts nothing because house entry clears the donation count.
    ServiceReceipt result = written;
    result.gold = written.gold - sanctumPrice;
    result.reputation = donated(written.reputation, 1);
    return result;
}

static Time castTime(const ServiceReceipt &start, const ServiceReceipt &written) {
    // Dates the saved Hour of Power by its Heroism expiry, which must fall between the two Save menu saves.
    const Time cast = Time::fromTicks(written.hourOfPower[1].expireTimeTicks) - hourOfPowerDuration(weekday(start.time) + 1);
    EXPECT_GT(cast, Time::fromTicks(start.time));
    EXPECT_LE(cast, Time::fromTicks(written.time));
    return cast;
}

static void waitAnHour(EngineController &game) {
    // Waits one hour on the Rest screen, so the dawn after a tavern night reaches the banks' opening hour.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8BankTempleProfile, DISABLED_WriteProfile) {
    // A deposit and Sanctum donations must leave the purse, the account, the local reputation and Hour of Power in an
    // ordinary Save menu save, as the starting save and the donation rules predict.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    restAtDaggerWoundTavern(game);
    waitAnHour(game);
    const std::string ravenshore = authoredVenues(HOUSE_TYPE_TEMPLE).at(sanctum);
    ASSERT_EQ(authoredVenues(HOUSE_TYPE_BANK).at(ravenshoreBank), ravenshore);
    enterVenue(game, ravenshore, sanctum);
    game.goToGame();
    pParty->SetGold(purse); // Purse fixture.
    saveClassProfile(game, true);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    const ServiceReceipt start = savedReceipt("save000.mm8");
    ASSERT_EQ(weekday(start.time), 1);
    ASSERT_EQ(pParty->uCurrentDayOfMonth % 7, 1);
    ASSERT_GE(pParty->uCurrentHour, 6); // The banks open at six.
    EXPECT_EQ(start.map, ravenshore);
    EXPECT_EQ(start.gold, static_cast<uint64_t>(purse));
    EXPECT_EQ(start.bank, 0u);
    for (const MM8PartyBuff &buff : start.hourOfPower)
        EXPECT_EQ(buff.expireTimeTicks, 0);
    ASSERT_EQ(start.bless.size(), 1);
    EXPECT_EQ(start.bless[0].expireTimeTicks, 0);

    using Clock = std::pair<Time, bool>;
    auto clock = tapes.custom([] { return Clock(pParty->GetPlayingTime(), pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active()); });
    auto gold = tapes.gold();
    auto bank = tapes.bankGoldWord();
    auto reputation = tapes.reputation();
    test.startTaping();
    game.tick();
    enterVenue(game, ravenshore, ravenshoreBank);
    transfer(game, DIALOGUE_BANK_PUT_GOLD, std::to_string(deposit));
    game.goToGame();
    enterVenue(game, ravenshore, sanctum);
    donate(game);
    donate(game);
    donate(game);
    game.goToGame();

    EXPECT_EQ(gold, tape(200, 100, 75, 50, 25));
    EXPECT_EQ(bank, tape(0u, 100u));
    EXPECT_EQ(reputation.adjacentDeltas(), tape(-1, -1, -1));
    const auto cast = std::ranges::find(clock, true, &Clock::second); // The clock stands still inside the Sanctum.
    ASSERT_NE(cast, clock.end());
    const Time observedCastTime = cast->first; // Saving records more frames and can invalidate tape iterators.
    const ServiceReceipt expected = writerContract(start, observedCastTime);
    expectServices(liveReceipt(), expected);
    saveClassProfile(game, false);
    const ServiceReceipt written = savedReceipt("save000.mm8");
    expectServices(written, expected);
    EXPECT_EQ(castTime(start, written), observedCastTime);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8BankTempleProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the purse, account, reputation and running Hour of Power that the starting save and the
    // donation rules predict. A donation on re-entry casts nothing, because entry clears the count, and quicksaves.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto before = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const ServiceReceipt start = savedReceipt("save000.mm8.bak");
    const ServiceReceipt written = savedReceipt("save000.mm8");
    const ServiceReceipt expected = writerContract(start, castTime(start, written));
    expectServices(written, expected);
    loadClassProfile(game, "save000.mm8");
    expectServices(liveReceipt(), expected);
    EXPECT_GE(pParty->GetPlayingTime(), Time::fromTicks(written.time));
    EXPECT_GT(pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime, pParty->GetPlayingTime());
    ASSERT_EQ(pParty->uCurrentDayOfMonth % 7, 1);

    auto gold = tapes.gold();
    auto reputation = tapes.reputation();
    auto haste = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime; });
    test.startTaping();
    game.tick();
    enterVenue(game, expected.map, sanctum);
    donate(game);
    game.goToGame();

    const ServiceReceipt continued = continuedContract(expected);
    EXPECT_EQ(gold, tape(static_cast<int>(expected.gold), static_cast<int>(continued.gold)));
    EXPECT_EQ(reputation.adjacentDeltas(), tape(-1));
    EXPECT_EQ(haste, tape(Time::fromTicks(expected.hourOfPower[0].expireTimeTicks)));
    expectServices(liveReceipt(), continued);
    quicksave(game);
    expectServices(savedReceipt("quicksave0.mm8"), continued);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
}

GAME_TEST(MM8BankTempleProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process finds both saves as the starting save and the rules predict, reloads the quicksave and
    // rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto before = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const ServiceReceipt start = savedReceipt("save000.mm8.bak");
    const ServiceReceipt written = savedReceipt("save000.mm8");
    const ServiceReceipt retained = savedReceipt("quicksave0.mm8");
    const ServiceReceipt expected = writerContract(start, castTime(start, written));
    expectServices(written, expected);
    const ServiceReceipt continued = continuedContract(expected);
    expectServices(retained, continued);
    EXPECT_GE(retained.time, written.time);
    loadClassProfile(game, "quicksave0.mm8");
    expectServices(liveReceipt(), continued);
    EXPECT_GT(pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime, pParty->GetPlayingTime());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
