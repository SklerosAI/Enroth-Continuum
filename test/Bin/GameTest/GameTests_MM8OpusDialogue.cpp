#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Core/Time/Time.h"

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Party.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIHouses.h"

#include "Media/MediaPlayer.h"

#include "Utility/ScopeGuard.h"

static constexpr int deliveryNpc = 1; // bounty_test::recruitDeliveryCleric's delivery giver.
static constexpr int clericNpc = 32; // bounty_test::recruitDeliveryCleric's recruit.
static constexpr HouseId deliveryHouse = static_cast<HouseId>(173);
static constexpr HouseId clericHouse = static_cast<HouseId>(237);

enum class HouseExitInput {
    HOUSE_EXIT_INPUT_BUTTON,
    HOUSE_EXIT_INPUT_ESCAPE
};
using enum HouseExitInput;

struct GreetingResident {
    HouseId house = HOUSE_INVALID;
    int npc = 0;
};

static std::string withoutWhitespace(std::string_view text) {
    std::string result;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            result.push_back(c);
    return result;
}

static bool drewText(const TestMultiTape<std::string> &texts, size_t firstFrame, std::string_view expected) {
    // The dialogue panel word-wraps its text, so line breaks are not part of the comparison.
    const std::string wanted = withoutWhitespace(expected);
    for (size_t frame = firstFrame; frame < texts.size(); ++frame)
        for (const std::string &text : texts[frame])
            if (withoutWhitespace(text) == wanted)
                return true;
    return false;
}

static std::string greetedState(const NPCData &npc) {
    const bool first = static_cast<bool>(npc.flags & NPC_GREETED_FIRST);
    const bool second = static_cast<bool>(npc.flags & NPC_GREETED_SECOND);
    return second ? (first ? "both" : "second") : (first ? "first" : "none");
}

static bool isOpenNow(HouseId house) {
    // Selection filter only. It mirrors enterHouse's opening window so the chosen door needs no clock fixture.
    const int openHours = houseTable[house].uOpenTime;
    const int closeHours = houseTable[house].uCloseTime;
    const Time now = pParty->GetPlayingTime();
    const Time day = Time::fromDays(now.toDays());
    const Time open = day + Duration::fromHours(openHours);
    const Time close = day + Duration::fromHours(closeHours);
    return closeHours > openHours ? now >= open && now <= close : now <= close || now >= open;
}

static GreetingResident findGreetingResident(std::initializer_list<int> reservedNpcs) {
    // An open out01 door whose only occupant is one unhired, not yet greeted NPC with two distinct greetings.
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (houseAnimation(houseTable[house].uAnimationID).house_npc_id != 0 || houseTable[house].uExitPicID != 0 || !isOpenNow(house))
            continue;
        int resident = 0;
        int residents = 0;
        for (int i = 1; i < pNPCStats->uNumNewNPCs; ++i) {
            const NPCData &npc = pNPCStats->pNPCData[i];
            if (npc.house == house && !(npc.flags & NPC_HIRED)) {
                resident = i;
                ++residents;
            }
        }
        if (residents != 1 || std::ranges::find(reservedNpcs, resident) != reservedNpcs.end())
            continue;
        const NPCData &npc = pNPCStats->pNPCData[resident];
        if (npc.greetingIndex <= 0 || npc.greetingIndex >= std::ssize(pNPCStats->pNPCGreetings) || greetedState(npc) != "none")
            continue;
        const NPCGreeting &greeting = pNPCStats->pNPCGreetings[npc.greetingIndex];
        const std::string first = withoutWhitespace(greeting.pGreeting1);
        const std::string later = withoutWhitespace(greeting.pGreeting2);
        if (!first.empty() && !later.empty() && first != later)
            return {house, resident};
    }
    return {};
}

static void enterTempleWithSpace(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(9316, 9386, 1792), 0); // Mystic Medicine's doorstep.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void leaveHouse(EngineController &game, HouseExitInput input) {
    // A resident's conversation backs out to the house before the house itself closes.
    for (int press = 0; press < 3 && current_screen_type == SCREEN_HOUSE; ++press) {
        if (input == HOUSE_EXIT_INPUT_BUTTON) {
            game.pressGuiButton("House_Exit");
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8HouseDialogue, EveryVisitGreetsAnimatesAndClosesAndReentryNeverReoffersARecruit) {
    // House returns retain greeting progression, room playback and recruit ownership.
    // The opening clock, doorstep placement and enabled room video are declared prerequisites.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    ASSERT_EQ(pMovie_Track, nullptr);
    ASSERT_FALSE(gameTimer->isPaused());

    // A proprietor house, entered twice with Space and left once with the exit button and once with Escape.
    auto screens = tapes.screen();
    auto houses = tapes.house();
    auto sounds = tapes.sounds();
    auto paused = tapes.custom([] { return gameTimer->isPaused(); });
    auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
    auto animation = tapes.custom([] { return window_SpeakInHouse ? uCurrentHouse_Animation : -1; });
    auto houseClock = tapes.custom([] { return window_SpeakInHouse ? pParty->GetPlayingTime() : Time(); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
    const HouseId temple = window_SpeakInHouse->houseId();
    ASSERT_EQ(houseTable[temple].uType, HOUSE_TYPE_TEMPLE);
    const HouseAnimDescr room = houseAnimation(houseTable[temple].uAnimationID);
    ASSERT_NE(static_cast<int>(room.uRoomSoundId), 0);
    ASSERT_TRUE(pMediaPlayer->hasHouseMoviePayload(room.video_name));
    game.tick(10); // A second inside while the room movie loops.
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_BUTTON));
    ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
    game.tick(10);
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_ESCAPE));
    test.stopTaping();

    const int roomAnimation = houseTable[temple].uAnimationID;
    const int roomSounds = 30000 + 100 * room.uRoomSoundId;
    const SoundId greeting = static_cast<SoundId>(roomSounds + static_cast<int>(std::to_underlying(HOUSE_SOUND_GENERAL_GREETING)));
    const SoundId goodbye = static_cast<SoundId>(roomSounds + static_cast<int>(std::to_underlying(HOUSE_SOUND_TEMPLE_GOODBYE)));
    const auto roomSpeech = sounds.flatten().filter([roomSounds](SoundId id) {
        return std::to_underlying(id) > roomSounds && std::to_underlying(id) < roomSounds + 100;
    });
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME));
    EXPECT_EQ(houses, tape(HOUSE_INVALID, temple, HOUSE_INVALID, temple, HOUSE_INVALID));
    EXPECT_EQ(roomSpeech, tape(greeting, goodbye, greeting, goodbye));
    EXPECT_EQ(paused, tape(false, true, false, true, false));
    EXPECT_EQ(movie, tape(false, true, false, true, false));
    EXPECT_EQ(animation, tape(-1, roomAnimation, -1, roomAnimation, -1));
    ASSERT_EQ(houseClock.size(), 5u);
    EXPECT_EQ(houseClock[0], Time());
    EXPECT_NE(houseClock[1], Time());
    EXPECT_EQ(houseClock[2], Time());
    EXPECT_GT(houseClock[3], houseClock[1]); // The clock ran again between the two visits.
    EXPECT_EQ(houseClock[4], Time());

    // A resident house, entered three times.
    const GreetingResident resident = findGreetingResident({deliveryNpc, clericNpc});
    ASSERT_NE(resident.house, HOUSE_INVALID) << "No open single-resident out01 house has two distinct unread greetings";
    const NPCGreeting &lines = pNPCStats->pNPCGreetings[pNPCStats->pNPCData[resident.npc].greetingIndex];
    auto greeted = tapes.custom([npc = resident.npc] { return greetedState(pNPCStats->pNPCData[npc]); });
    auto texts = tapes.allGUIWindowsText();
    test.startTaping();
    for (int visit = 0; visit < 3; ++visit) {
        SCOPED_TRACE(visit);
        const size_t firstFrame = texts.size();
        pack_test::enterOutdoorHouse(game, "out01.odm", resident.house);
        ASSERT_EQ(currentHouseNpc, 0);
        ASSERT_EQ(houseNpcs[0].npc, &pNPCStats->pNPCData[resident.npc]);
        game.tick(); // The resident's topic screen presents its greeting.
        EXPECT_TRUE(drewText(texts, firstFrame, visit == 0 ? lines.pGreeting1 : lines.pGreeting2));
        EXPECT_FALSE(drewText(texts, firstFrame, visit == 0 ? lines.pGreeting2 : lines.pGreeting1));
        ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_ESCAPE));
    }
    test.stopTaping();
    EXPECT_EQ(greeted, tape(std::string("none"), std::string("first"), std::string("second")));

    // The Cleric's house: recruited through ordinary dialogue, then entered twice more.
    NPCData &cleric = pNPCStats->pNPCData[clericNpc];
    auto partySize = tapes.custom([] { return static_cast<int>(pParty->pCharacters.size()); });
    auto roster = tapes.custom([] {
        std::vector<int> ids;
        for (size_t i = 0; i < pParty->pCharacters.size(); ++i)
            ids.push_back(static_cast<int>(pParty->pCharacters.rosterIdAt(i)));
        return ids;
    });
    auto hired = tapes.custom([&cleric] { return cleric.Hired(); });
    auto registered = tapes.questBit(static_cast<QuestBit>(402)); // The Cleric's Inn registration.
    auto offered = tapes.custom([&cleric] {
        return std::ranges::any_of(houseNpcs, [&cleric](const HouseNpcDesc &desc) { return desc.npc == &cleric; });
    });
    auto visits = tapes.house();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(bounty_test::recruitDeliveryCleric(game));
    for (int reentry = 0; reentry < 2; ++reentry) {
        SCOPED_TRACE(reentry);
        pack_test::enterOutdoorHouse(game, "out01.odm", clericHouse);
        ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_ESCAPE));
    }
    test.stopTaping();
    EXPECT_EQ(partySize, tape(1, 2));
    EXPECT_EQ(roster, tape(std::vector<int>{0}, std::vector<int>{0, 2}));
    EXPECT_EQ(hired, tape(false, true));
    EXPECT_EQ(registered, tape(false, true));
    EXPECT_EQ(offered, tape(false, true, false));
    EXPECT_EQ(visits, tape(HOUSE_INVALID, deliveryHouse, HOUSE_INVALID, clericHouse, HOUSE_INVALID, clericHouse,
                           HOUSE_INVALID, clericHouse, HOUSE_INVALID));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("proprietor_visits", 2);
    testing::Test::RecordProperty("resident_visits", 3);
    testing::Test::RecordProperty("recruit_house_reentries", 2);
}
