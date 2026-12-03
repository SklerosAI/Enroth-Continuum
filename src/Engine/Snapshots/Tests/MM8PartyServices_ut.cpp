#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8PartyServices.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8PartyServices.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static MM8PartyRecord serviceBacking() {
    std::string bytes(MM8PartyRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 37 + i / 11 + 173) & 255);
    return MM8PartyRecord(Blob::fromString(std::move(bytes)));
}

static std::string serviceBytes(const MM8PartyRecord &record) {
    return {reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size()};
}

static MM8PartyServices supportedServices() {
    MM8PartyServices fields;
    fields.bountyNextGenerationTicks = {0, 1, -1, INT64_MIN, INT64_MAX};
    fields.bountyTargets = {1, 17, 52, 195, 198};
    fields.bountyKilled = {0, 1, 0, 1, 1};
    fields.bountyProgress = {0, 1, 10, 32768, UINT16_MAX};
    fields.arenaSelection = 88;
    fields.arenaWins = {0, 1, 128, 255};
    fields.armageddonTicks = 256;
    fields.armageddonSkill = 63;
    return fields;
}

static MM8PartyServicesContext serviceContext() {
    const std::array<MonsterId, 5> ids = {static_cast<MonsterId>(1), static_cast<MonsterId>(17),
        static_cast<MonsterId>(52), static_cast<MonsterId>(195), static_cast<MonsterId>(198)};
    return MM8PartyServicesContext(GameTitle::MM8, ids);
}

static std::unique_ptr<Party> serviceParty(GameTitle title = GameTitle::MM8) {
    auto result = std::make_unique<Party>();
    result->pCharacters.configureForTitle(title);
    result->armageddonForceCount = 0;
    return result;
}

UNIT_TEST(MM8PartyServices, RawFullWidthPatternRoundTripAndExactOffsetsPreserveEveryOtherByte) {
    auto record = serviceBacking();
    const auto before = serviceBytes(record);
    const auto fields = readMM8PartyServices(record);
    replaceMM8PartyServices(fields, &record);
    EXPECT_EQ(serviceBytes(record), before);
    MM8PartyServices edited;
    edited.bountyNextGenerationTicks = {INT64_MIN, -1, 0, 1, INT64_MAX};
    edited.bountyTargets = {UINT16_MAX, 0, 32768, 198, 195};
    edited.bountyKilled = {2, UINT16_MAX, 32768, 0, 1};
    edited.bountyProgress = {UINT16_MAX, 10, 0, 32768, 1};
    edited.arenaSelection = INT8_MIN;
    edited.arenaWins = {255, 128, 1, 0};
    edited.armageddonTicks = INT32_MIN;
    edited.armageddonSkill = INT32_MAX;
    replaceMM8PartyServices(edited, &record);
    EXPECT_EQ(readMM8PartyServices(record), edited);
    auto expected = before;
    auto write = [&](size_t offset, size_t width, uint64_t value) {
        for (size_t byte = 0; byte < width; ++byte)
            expected[offset + byte] = static_cast<char>(value >> (8 * byte));
    };
    for (size_t row = 0; row < 5; ++row) {
        write(0x3C + row * 8, 8, static_cast<uint64_t>(edited.bountyNextGenerationTicks[row]));
        write(0x760 + row * 2, 2, edited.bountyTargets[row]);
        write(0x76A + row * 2, 2, edited.bountyKilled[row]);
        write(0x774 + row * 2, 2, edited.bountyProgress[row]);
    }
    write(0x7CF, 1, 128);
    for (size_t tier = 0; tier < 4; ++tier)
        write(0x7D0 + tier, 1, edited.arenaWins[tier]);
    write(0x91F74, 4, static_cast<uint64_t>(edited.armageddonTicks));
    write(0x91F78, 4, static_cast<uint64_t>(edited.armageddonSkill));
    EXPECT_EQ(serviceBytes(record), expected);
}

UNIT_TEST(MM8PartyServices, RawWidthRefusalsLeaveOriginalBackingUnchanged) {
    auto record = serviceBacking();
    const auto before = serviceBytes(record);
    const std::vector<std::function<void(MM8PartyServices *)>> invalid = {
        [](auto *f) { f->bountyTargets[4] = 65536; },
        [](auto *f) { f->bountyKilled[4] = UINT64_MAX; },
        [](auto *f) { f->bountyProgress[4] = 65536; },
        [](auto *f) { f->arenaSelection = -129; },
        [](auto *f) { f->arenaSelection = 128; },
        [](auto *f) { f->arenaWins[3] = 256; },
        [](auto *f) { f->armageddonTicks = INT64_MIN; },
        [](auto *f) { f->armageddonSkill = static_cast<int64_t>(INT32_MAX) + 1; },
    };
    for (size_t index = 0; index < invalid.size(); ++index) {
        SCOPED_TRACE(index);
        auto fields = supportedServices();
        invalid[index](&fields);
        EXPECT_THROW(replaceMM8PartyServices(fields, &record), Exception);
        EXPECT_EQ(serviceBytes(record), before);
    }
}

UNIT_TEST(MM8PartyServices, AllFiveBoardsUseCopiedNativeCatalogAndPreserveLegacyAndCharacterOwners) {
    std::vector<MonsterId> ids = {static_cast<MonsterId>(198), static_cast<MonsterId>(1), static_cast<MonsterId>(17),
        static_cast<MonsterId>(52), static_cast<MonsterId>(195), static_cast<MonsterId>(1)};
    const MM8PartyServicesContext context(GameTitle::MM8, ids);
    ids.clear();
    EXPECT_TRUE(context.containsMonster(static_cast<MonsterId>(198)));
    EXPECT_TRUE(context.containsMonster(MONSTER_INVALID));
    EXPECT_FALSE(context.containsMonster(static_cast<MonsterId>(197)));
    EXPECT_THROW(MM8PartyServicesContext(GameTitle::MM7, ids), Exception);
    const std::array<MonsterId, 1> bad = {static_cast<MonsterId>(65536)};
    EXPECT_THROW(MM8PartyServicesContext(GameTitle::MM8, bad), Exception);
    auto party = serviceParty();
    party->uNumGold = 12345;
    party->pCharacters.rosterAt(49).health = 777;
    party->monster_id_for_hunting[HOUSE_TOWN_HALL_HARMONDALE] = MONSTER_DRAGON_A;
    party->monster_for_hunting_killed[HOUSE_TOWN_HALL_HARMONDALE] = true;
    party->PartyTimes.bountyHuntNextGenTime[HOUSE_TOWN_HALL_HARMONDALE] = Time::fromTicks(555);
    auto record = serviceBacking();
    const auto fields = supportedServices();
    replaceMM8PartyServices(fields, &record);
    applyMM8PartyServices(record, context, party.get());
    for (size_t row = 0; row < 5; ++row) {
        EXPECT_EQ(party->mm8BountyBoards[row].nextGeneration.ticks(), fields.bountyNextGenerationTicks[row]);
        EXPECT_EQ(std::to_underlying(party->mm8BountyBoards[row].target), fields.bountyTargets[row]);
        EXPECT_EQ(party->mm8BountyBoards[row].killed, fields.bountyKilled[row] != 0);
        EXPECT_EQ(party->mm8BountyBoards[row].progress, fields.bountyProgress[row]);
    }
    EXPECT_EQ(party->arenaState, ARENA_STATE_FIGHTING);
    EXPECT_EQ(party->arenaLevel, ARENA_LEVEL_LORD);
    EXPECT_EQ(party->armageddon_timer, 256_ticks);
    EXPECT_EQ(party->armageddonDamage, 63);
    EXPECT_EQ(party->uNumGold, 12345);
    EXPECT_EQ(party->pCharacters.rosterAt(49).health, 777);
    EXPECT_EQ(party->monster_id_for_hunting[HOUSE_TOWN_HALL_HARMONDALE], MONSTER_DRAGON_A);
    EXPECT_TRUE(party->monster_for_hunting_killed[HOUSE_TOWN_HALL_HARMONDALE]);
    EXPECT_EQ(party->PartyTimes.bountyHuntNextGenTime[HOUSE_TOWN_HALL_HARMONDALE].ticks(), 555);
    const auto before = serviceBytes(record);
    captureMM8PartyServices(*party, record, context, &record); // Aliased capture retains all unowned bytes.
    EXPECT_EQ(serviceBytes(record), before);
}

UNIT_TEST(MM8PartyServices, ArenaStatesAndAllFourNativeTierBytesTranslateWithoutLegacyEnumCasts) {
    const auto context = serviceContext();
    auto party = serviceParty();
    auto record = serviceBacking();
    for (int selection : {0, -1, 85, 86, 87, 88}) {
        SCOPED_TRACE(selection);
        auto fields = supportedServices();
        fields.arenaSelection = selection;
        replaceMM8PartyServices(fields, &record);
        applyMM8PartyServices(record, context, party.get());
        EXPECT_EQ(party->arenaState, selection == 0 ? ARENA_STATE_INITIAL : selection == -1 ? ARENA_STATE_WON : ARENA_STATE_FIGHTING);
        const std::array<ArenaLevel, 4> levels = {ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD};
        EXPECT_EQ(party->arenaLevel, selection >= 85 ? levels[selection - 85] : ARENA_LEVEL_INVALID);
        for (size_t tier = 0; tier < 4; ++tier)
            EXPECT_EQ(party->uNumArenaWins[levels[tier]], fields.arenaWins[tier]);
        const auto before = serviceBytes(record);
        captureMM8PartyServices(*party, record, context, &record);
        EXPECT_EQ(serviceBytes(record), before);
    }
}

UNIT_TEST(MM8PartyServices, LateSemanticApplyRefusalsLeaveAllExistingRuntimeOwnersUnchanged) {
    const auto context = serviceContext();
    auto party = serviceParty();
    auto record = serviceBacking();
    const auto original = supportedServices();
    replaceMM8PartyServices(original, &record);
    applyMM8PartyServices(record, context, party.get());
    const auto boards = party->mm8BountyBoards;
    const auto state = party->arenaState;
    const auto level = party->arenaLevel;
    const auto wins = party->uNumArenaWins;
    const auto time = party->armageddon_timer;
    const auto power = party->armageddonDamage;
    const std::vector<std::function<void(MM8PartyServices *)>> invalid = {
        [](auto *f) { f->bountyKilled[4] = 2; },
        [](auto *f) { f->bountyTargets[4] = 197; },
        [](auto *f) { f->arenaSelection = 1; },
        [](auto *f) { f->arenaSelection = 84; },
        [](auto *f) { f->arenaSelection = 89; },
        [](auto *f) { f->armageddonTicks = -1; },
        [](auto *f) { f->armageddonTicks = 418; },
        [](auto *f) { f->armageddonSkill = INT32_MAX; },
    };
    for (size_t index = 0; index < invalid.size(); ++index) {
        SCOPED_TRACE(index);
        auto fields = original;
        fields.bountyTargets[0] = 0; // A valid early edit must not publish when a later field refuses.
        invalid[index](&fields);
        replaceMM8PartyServices(fields, &record);
        EXPECT_THROW(applyMM8PartyServices(record, context, party.get()), Exception);
        EXPECT_EQ(party->mm8BountyBoards, boards);
        EXPECT_EQ(party->arenaState, state);
        EXPECT_EQ(party->arenaLevel, level);
        EXPECT_EQ(party->uNumArenaWins, wins);
        EXPECT_EQ(party->armageddon_timer, time);
        EXPECT_EQ(party->armageddonDamage, power);
    }
    replaceMM8PartyServices(original, &record);
    party->armageddonForceCount = 60;
    auto lateInvalid = original;
    lateInvalid.armageddonSkill = INT32_MAX;
    replaceMM8PartyServices(lateInvalid, &record);
    EXPECT_THROW(applyMM8PartyServices(record, context, party.get()), Exception);
    EXPECT_EQ(party->armageddonForceCount, 60);
    replaceMM8PartyServices(original, &record);
    EXPECT_NO_THROW(applyMM8PartyServices(record, context, party.get()));
    EXPECT_EQ(party->armageddonForceCount, 0);
    EXPECT_EQ(party->mm8BountyBoards, boards);
    auto legacy = serviceParty(GameTitle::MM7);
    EXPECT_THROW(applyMM8PartyServices(record, context, legacy.get()), Exception);
}

UNIT_TEST(MM8PartyServices, CurrentEditsCaptureOnlyTheirNativeOwnersAndLateCaptureRefusesAtomically) {
    const auto context = serviceContext();
    auto party = serviceParty();
    auto original = serviceBacking();
    auto fields = supportedServices();
    replaceMM8PartyServices(fields, &original);
    applyMM8PartyServices(original, context, party.get());
    party->mm8BountyBoards[4] = {Time::fromTicks(123456789), MONSTER_INVALID, false};
    party->arenaState = ARENA_STATE_WON;
    party->arenaLevel = ARENA_LEVEL_INVALID;
    party->uNumArenaWins[ARENA_LEVEL_PAGE] = 255;
    party->armageddon_timer = 0_ticks;
    party->armageddonDamage = 7;
    fields.bountyNextGenerationTicks[4] = 123456789;
    fields.bountyTargets[4] = fields.bountyKilled[4] = 0;
    fields.bountyProgress[4] = 0;
    fields.arenaSelection = -1;
    fields.arenaWins[0] = 255;
    fields.armageddonTicks = 0;
    fields.armageddonSkill = 7;
    auto expected = original;
    replaceMM8PartyServices(fields, &expected);
    auto captured = serviceBacking();
    captureMM8PartyServices(*party, original, context, &captured);
    EXPECT_EQ(serviceBytes(captured), serviceBytes(expected));
    const auto before = serviceBytes(captured);
    party->armageddonDamage = INT32_MAX;
    EXPECT_THROW(captureMM8PartyServices(*party, original, context, &captured), Exception);
    EXPECT_EQ(serviceBytes(captured), before);
    party->armageddonDamage = 7;
    party->arenaLevel = ARENA_LEVEL_PAGE; // Claimed native byte retains no tier; don't silently discard it.
    EXPECT_THROW(captureMM8PartyServices(*party, original, context, &captured), Exception);
    EXPECT_EQ(serviceBytes(captured), before);
    party->arenaLevel = ARENA_LEVEL_INVALID;
    for (int transient : {INT32_MIN, -1, 0, 1, 60, INT32_MAX}) {
        party->armageddonForceCount = transient;
        EXPECT_NO_THROW(captureMM8PartyServices(*party, original, context, &captured));
        EXPECT_EQ(serviceBytes(captured), before);
    }
}
