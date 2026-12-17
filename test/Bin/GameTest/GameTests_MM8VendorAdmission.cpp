#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8VendorTestHelpers.h"

#include "Engine/Localization.h"
#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/HouseTable.h"
#include "GUI/UI/UIStatusBar.h"

struct MM8AdmissionVenue {
    const char *map;
    int house;
    bool shop;
};

static constexpr std::array<MM8AdmissionVenue, 11> mm8AdmissionVenues = {{
    MM8AdmissionVenue{"out01.odm", 1, true}, {"out01.odm", 15, true},
    {"out01.odm", 29, true}, {"out01.odm", 42, true},
    {"out01.odm", 139, false}, {"out02.odm", 140, false}, {"out02.odm", 148, false},
    {"out03.odm", 141, false}, {"out03.odm", 147, false},
    {"out06.odm", 143, false}, {"out07.odm", 142, false}
}};

struct MM8AdmissionStock {
    std::vector<MM8ItemRecord> items;
    std::vector<Time> deadlines;
    int64_t gold;
    bool operator==(const MM8AdmissionStock &) const = default;
};

static MM8AdmissionStock mm8AdmissionStock() {
    MM8AdmissionStock result;
    const auto &context = engine->_mm8SessionResources->view().inventory;
    for (int number = 1; number <= 52; ++number) {
        const HouseId house = static_cast<HouseId>(number);
        result.deadlines.push_back(pParty->PartyTimes.shopNextRefreshTime[house]);
        for (const auto &bank : {pParty->standartItemsInShops[house], pParty->specialItemsInShops[house]})
            for (const Item &item : bank)
                result.items.push_back(captureMM8WorldItem(item, context));
    }
    for (size_t guild = 0; guild < pParty->mm8SpellBooksInGuilds.size(); ++guild) {
        result.deadlines.push_back(pParty->mm8GuildNextRefreshTime[static_cast<HouseId>(139 + guild)]);
        for (const auto &group : pParty->mm8SpellBooksInGuilds[guild])
            for (const Item &item : group)
                result.items.push_back(captureMM8WorldItem(item, context));
    }
    result.gold = pParty->GetGold();
    return result;
}

static void mm8AdmissionHour(int hour) {
    // Calendar placement is a prerequisite, never evidence of elapsed waiting or deadline expiry.
    pParty->playing_time = Time::fromDays(2) + Duration::fromHours(hour) + Duration::fromMinutes(30);
}

static bool mm8AdmissionOpen(HouseId house, int hour) {
    const auto &row = houseTable[house];
    const int minute = 60 * hour + 30;
    return row.uCloseTime > row.uOpenTime ? minute >= 60 * row.uOpenTime && minute <= 60 * row.uCloseTime :
        minute <= 60 * row.uCloseTime || minute >= 60 * row.uOpenTime;
}

GAME_TEST(MM8VendorAdmission, EnabledEntryRefreshConservesEveryStockOnClosedAndBannedDoorsBeforeNativeGuildAdmission) {
    // Refused doors must not create a vendor window or consume its one-refresh visit.
    MM8VendorRefreshFlags flags(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (const auto &venue : mm8AdmissionVenues) {
        SCOPED_TRACE(venue.house);
        const HouseId house = static_cast<HouseId>(venue.house);
        int openHour = -1;
        int closedHour = -1;
        for (int hour = 0; hour < 24; ++hour) {
            if (mm8AdmissionOpen(house, hour)) {
                if (openHour < 0)
                    openHour = hour;
            } else {
                closedHour = hour;
            }
        }
        ASSERT_GE(openHour, 0);
        mm8AdmissionHour(openHour);
        pParty->PartyTimes.shopBanTimes[house] = Time();
        flags.setEnabled(false);
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, venue.map, house));
        const Vec3f door = pParty->pos;
        const int yaw = pParty->_viewYaw;
        const int pitch = pParty->_viewPitch;
        game.goToGame();
        flags.setEnabled(true);
        int doorFace = -1;
        for (size_t face = 0; face < pOutdoor->faces.size(); ++face) {
            const auto &surface = pOutdoor->faces[face];
            if (!surface.Clickable() || !engine->_localEventMap.isInteractive(surface.eventId) ||
                !std::ranges::any_of(engine->_localEventMap.function(surface.eventId), [house](const EvtInstruction &instruction) {
                    return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
                }))
                continue;
            try {
                game.pointMouseAtFace(face);
                doorFace = face;
                break;
            } catch (const Exception &) {
            }
        }
        ASSERT_GE(doorFace, 0);
        const auto knock = [&] {
            game.teleportTo(engine->_currentLoadedMapId, door, yaw * 360 / 2048, pitch * 360 / 2048);
            game.pointMouseAtFace(doorFace);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        };
        auto stock = tapes.custom(&mm8AdmissionStock);
        auto screen = tapes.custom([] { return current_screen_type; });
        auto status = tapes.statusBar();
        if (closedHour >= 0) {
            mm8AdmissionHour(closedHour);
            engine->_statusBar->clearAll();
            test.startTaping();
            game.tick();
            knock();
            EXPECT_EQ(stock, tape(stock.front()));
            EXPECT_EQ(screen, tape(SCREEN_GAME));
            EXPECT_FALSE(status.back().empty());
            EXPECT_EQ(window_SpeakInHouse, nullptr);
            test.stopTaping();
        }
        mm8AdmissionHour(openHour);
        if (venue.shop) {
            pParty->PartyTimes.shopBanTimes[house] = pParty->GetPlayingTime() + Duration::fromDays(1);
            const Time ban = pParty->PartyTimes.shopBanTimes[house];
            engine->_statusBar->clearAll();
            test.startTaping();
            game.tick();
            knock();
            EXPECT_EQ(stock, tape(stock.front()));
            EXPECT_EQ(screen, tape(SCREEN_GAME));
            EXPECT_EQ(pParty->PartyTimes.shopBanTimes[house], ban);
            EXPECT_CONTAINS(status, localization->str(LSTR_YOUVE_BEEN_BANNED_FROM_THIS_SHOP));
            EXPECT_EQ(window_SpeakInHouse, nullptr);
            test.stopTaping();
            pParty->PartyTimes.shopBanTimes[house] = Time();
        }
        // Native MM8 guilds have no membership requirement, unlike the sibling-title guild policy.
        const auto questBits = pParty->_questBits;
        test.startTaping();
        game.tick();
        knock();
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_TRUE(window_SpeakInHouse);
        ASSERT_EQ(window_SpeakInHouse->houseId(), house);
        EXPECT_NE(stock.front(), stock.back());
        EXPECT_EQ(pParty->_questBits, questBits);
        const Time expected = pParty->GetPlayingTime() + Duration::fromDays(houseTable[house].generation_interval_days);
        EXPECT_EQ(venue.shop ? pParty->PartyTimes.shopNextRefreshTime[house] : pParty->mm8GuildNextRefreshTime[house], expected);
        test.stopTaping();
        game.goToGame();
    }
}
