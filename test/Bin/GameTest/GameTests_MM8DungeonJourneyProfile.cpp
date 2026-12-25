#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Library/Serialization/Serialization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Snapshots/MM8ChestSnapshot.h"

namespace dungeon_journey_test {

static constexpr std::array<Vec2f, 21> firstIslandRoute = {{
    {-256, 5376}, {256, 5376}, {256, 4352}, {768, 4352}, {768, 3840}, {256, 3840}, {256, 2816},
    {-256, 2816}, {-256, 2304}, {-768, 2304}, {-768, 1792}, {-8960, 1792}, {-8960, 768}, {-9472, 768},
    {-9472, -1280}, {-9984, -1280}, {-9984, -2816}, {-11520, -2816}, {-11520, -4864},
    {-12544, -4864}, {-12544, -9472},
}};

static constexpr std::array<Vec2f, 5> secondIsland = {{
    {-21760, -1280}, {-21760, 6912}, {-20736, 6912}, {-20736, 8448}, {-18880, 8448},
}};

static constexpr std::array<Vec2f, 8> templeApproach = {{
    {-14080, 14080}, {-14080, 15104}, {-13568, 15104}, {-13568, 16128}, {-12544, 16128},
    {-12800, 16000}, {-12800, 17400}, {-12800, 18564},
}};

static constexpr HouseId supplyTavern = static_cast<HouseId>(107);
static constexpr HouseId trainingHall = static_cast<HouseId>(89);
static constexpr HouseId townTemple = static_cast<HouseId>(74);
static constexpr std::array<Vec2f, 13> questStreetToTemple = {{
    {12508, 6240}, {12508, 5800}, {12000, 5800}, {10528, 5500}, {8000, 5500}, {8000, 6240}, {6000, 6240},
    {5800, 7600}, {5800, 8800}, {8400, 9450}, {8700, 9450}, {9050, 9450}, {9350, 9450},
}};
static constexpr int templeCampRations = 6; // Two combat retreats and one return camp at two rations each.
static constexpr std::array<Vec2f, 14> portalToTavern = {{
    journey_test::eastPortalApproach, {9470, 6240}, {6000, 6240}, {5800, 7600}, {5800, 8800}, {8400, 9450},
    {8000, 10300}, {6400, 10300}, {5888, 12032}, {4352, 12544}, {4352, 13056}, {2816, 13056},
    {2816, 11520}, {2628, 11264},
}};

// Native floor geometry supplies steering coordinates. Movement, stairs, doors, actors and traps remain live.
static constexpr std::array<Vec2f, 21> templeInterior = {{
    {-3008, -1536}, {-2800, -1536}, {-2800, -1088}, {-3264, -1088}, {-3264, -1536},
    {-2800, -1536}, {-2800, -224}, {-4080, -224}, {-4080, -1900}, {-2460, -1900},
    {-2460, -1344}, {-1792, -1344}, {-1664, -1344}, {-1536, -1408}, {-1408, -1536},
    {-1280, -1664}, {-1088, -1728}, {-896, -1728}, {-768, -1728}, {-400, -1440}, {64, -768},
}};

/**
 * From the foot of the entrance tower back up to its door. Reach each landing before turning. The descent permits
 * drops that a reversed centerline cannot climb.
 */
static constexpr std::array<Vec2f, 12> ascendingTower = {{
    {-2752, -1344}, {-2752, -1900}, {-4080, -1900}, {-4080, -224}, {-2800, -224}, {-2800, -1536},
    {-3264, -1536}, {-3264, -1088}, {-2752, -1088}, {-2752, -1536}, {-3008, -1536}, {-3008, -1696},
}};

static constexpr float hallWestAisle = -448; // West of blocks 94 to 99, which the ramp down into the hall raises (event 512).

static constexpr std::array<Vec2f, 9> bookAlcoveRoute = {{
    {-448, 1152}, {-448, 1344}, {-352, 1344}, {-288, 1344}, {-224, 1344}, {-160, 1344},
    {64, 1344}, {64, 1536}, {64, 1792},
}};

template<size_t N>
static void reverseLeg(EngineController &game, std::string_view name, const std::array<Vec2f, N> &points) {
    auto reverse = points;
    std::ranges::reverse(reverse);
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, name, reverse));
}

static void walkStreets(EngineController &game, std::string_view name, std::span<const Vec2f> points) {
    // walkTo side-steps both ways around townsfolk standing in the street, and unlike walkLeg it doesn't stop to fight.
    journey_test::phase(name);
    for (Vec2f point : points)
        ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, point));
}

static bool houseOpen(HouseId house) {
    const HouseData &venue = houseTable[house];
    const Time now = pParty->GetPlayingTime();
    const Time midnight = Time::fromDays(now.toDays());
    const Time open = midnight + Duration::fromHours(venue.uOpenTime);
    const Time close = midnight + Duration::fromHours(venue.uCloseTime);
    return venue.uCloseTime > venue.uOpenTime ? now >= open && now <= close : now <= close || now >= open;
}

static void waitForOpening(EngineController &game, HouseId house) {
    if (houseOpen(house))
        return;
    journey_test::tap(game, PlatformKey::KEY_R);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 24 && !houseOpen(house); ++hour) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && currentRestType != REST_NONE; ++frame)
            game.tick();
        ASSERT_EQ(currentRestType, REST_NONE);
    }
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_TRUE(houseOpen(house));
}

static void acceptQuest(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    ASSERT_EQ(count(book), 0);
    ASSERT_FALSE(pParty->_questBits[acceptedQuest]);
    openQuestHouse(game);
    auto quest = tapes.custom([] { return bool(pParty->_questBits[acceptedQuest]); });
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    auto experience = tapes.custom([] { return pParty->pCharacters[0].experience; });
    const int64_t initialGold = pParty->GetGold();
    const auto initialExperience = pParty->pCharacters[0].experience;
    test.startTaping();
    game.tick(); // Record the initial owners before submitting the native transaction.
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    EXPECT_EQ(quest, tape(false, true));
    EXPECT_EQ(gold, tape(initialGold));
    EXPECT_EQ(experience, tape(initialExperience));
    test.stopTaping();
    ASSERT_EQ(pNPCStats->pNPCData[34].dialogue_2_evt_id, 19);
    journey_test::closeToGame(game);
}

static void recruitAvailableCompanions(EngineController &game) {
    journey_test::phase("native-inn-companions");
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, static_cast<HouseId>(185)));
    for (int roster : {1, 7}) {
        ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
        const auto &member = pParty->pCharacters.rosterAt(roster);
        const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [&](const GUIButton *button) {
            return button->id.starts_with("MM8Inn_Offer") && button->label == member.name;
        });
        ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
        const std::string button = (*offer)->id;
        const size_t count = pParty->pCharacters.size();
        const auto inventory = journey_test::inventoryReceipt(member);
        game.pressGuiButton(button);
        game.tick();
        game.pressGuiButton("MM8Inn_Hire");
        game.tick();
        ASSERT_EQ(pParty->pCharacters.size(), count + 1);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(count), roster);
        EXPECT_EQ(journey_test::inventoryReceipt(pParty->pCharacters[count]), inventory);
    }
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "native-companions-save"));
}

static void crossIslandGates(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(crossPlate(game, 453, {-21528, -1384}));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(1)]);
    ASSERT_EQ(count(static_cast<ItemId>(617)), 0);
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "first-gate-save"));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "second-island", secondIsland));
    ASSERT_NO_FATAL_FAILURE(crossPlate(game, 466, {-13912, 14096}));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(2)]);
    ASSERT_EQ(count(static_cast<ItemId>(618)), 0);
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "second-gate-save"));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-approach", templeApproach));
}

static void returnThroughIslandPortals(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(reverseLeg(game, "return-temple-island", templeApproach));
    ASSERT_NO_FATAL_FAILURE(crossPlate(game, 467, {-18952, 8608}));
    ASSERT_NO_FATAL_FAILURE(reverseLeg(game, "return-second-island", secondIsland));
    ASSERT_NO_FATAL_FAILURE(crossPlate(game, 465, {-12496, -9728}));
    auto returnIsland = firstIslandRoute;
    std::ranges::reverse(returnIsland);
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-first-island", returnIsland, 70, true));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
}

static void buyCampFood(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    ASSERT_NO_FATAL_FAILURE(walkStreets(game, "portal-to-supply-tavern", std::span(portalToTavern).subspan(1)));
    ASSERT_NO_FATAL_FAILURE(waitForOpening(game, supplyTavern));
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, supplyTavern));
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
    ASSERT_EQ(houseTable[supplyTavern].fPriceMultiplier, templeCampRations);
    constexpr int baseFoodPrice = 2;
    const int price = std::max(1, PriceCalculator::applyMerchantDiscount(&pParty->activeCharacter(), baseFoodPrice));
    auto food = tapes.food();
    auto gold = tapes.gold();
    test.startTaping();
    game.tick();
    ASSERT_LT(food.front(), templeCampRations);
    ASSERT_GE(gold.front(), price);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_TAVERN_BUY_FOOD));
    test.stopTaping();
    ASSERT_EQ(food, tape(food.front(), templeCampRations));
    EXPECT_EQ(gold, tape(gold.front(), gold.front() - price));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

static bool badlyHurt() {
    return std::ranges::any_of(pParty->pCharacters, [](const Character &member) { return member.health < member.GetMaxHealth() / 2; });
}

static int hostilesNearParty() {
    return std::ranges::count_if(pActors, [](Actor &actor) {
        return actor.CanAct() && actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY &&
            (actor.pos.xy() - pParty->pos.xy()).length() < 3000;
    });
}

static void holdIslandLanding(EngineController &game) {
    // The island's monsters pursue the party from the portal landing as one pack. The party fights them there, steps
    // back through the portal to camp in town whenever a member is badly hurt, and comes back to fight on.
    journey_test::phase("hold-island-landing");
    int hostiles = hostilesNearParty();
    int quiet = 0;
    for (int frame = 0; frame < 3000 && hostiles && quiet < 300; frame += 4) {
        ASSERT_NO_FATAL_FAILURE(defendParty(game, true, badlyHurt));
        if (badlyHurt()) {
            ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
            ASSERT_NO_FATAL_FAILURE(camp(game));
            ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true));
        }
        game.tick(4);
        const int remaining = hostilesNearParty();
        quiet = remaining < hostiles ? 0 : quiet + 4;
        hostiles = remaining;
    }
    std::printf("Island landing held with %d hostiles near\n", hostiles);
    std::fflush(stdout);
}

static void outbound(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const std::array<Vec2f, 5> toPortal = {{{12508, 5800}, {12000, 5800}, {10528, 5500}, {10528, 4488}, {10112, 4488}}};
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-to-opening-portal", toPortal));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true));
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "opening-portal-save"));
    ASSERT_NO_FATAL_FAILURE(holdIslandLanding(game));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "inland-to-first-gate", firstIslandRoute, 70, true)); // A camp follows, so the casters spend their mana.
    ASSERT_NO_FATAL_FAILURE(camp(game));
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "first-island-rested-save"));
    ASSERT_NO_FATAL_FAILURE(crossIslandGates(game));
    ASSERT_NO_FATAL_FAILURE(camp(game));
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "temple-approach-rested-save"));
    if (pParty->GetFood() < templeCampRations) {
        ASSERT_NO_FATAL_FAILURE(returnThroughIslandPortals(game));
        ASSERT_NO_FATAL_FAILURE(buyCampFood(game, test, tapes));
        auto toPortal = portalToTavern;
        std::ranges::reverse(toPortal);
        ASSERT_NO_FATAL_FAILURE(walkStreets(game, "supply-tavern-to-portal", toPortal));
        ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true));
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "inland-to-first-gate", firstIslandRoute));
        ASSERT_NO_FATAL_FAILURE(crossIslandGates(game));
    }
    ASSERT_GE(pParty->GetFood(), templeCampRations);
    ASSERT_NO_FATAL_FAILURE(templeDoor(game, true));
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "temple-entry-save"));
}

static void raiseBookStairs(EngineController &game) {
    auto &counter = engine->_persistentVariables.mapVars[29];
    ASSERT_LE(counter, 4);
    if (pParty->pos.y > 1200) {
        const std::array<Vec2f, 2> toHall = {{{-448, 1152}, {64, 1152}}};
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "stair-base-to-controls", toHall, 70, true));
    }
    const std::array<std::pair<int, Vec2f>, 4> controls = {{{513, {-600, 896}}, {514, {724, 896}},
        {515, {-600, 0}}, {516, {724, 0}}}};
    for (size_t step = 0; step < controls.size(); ++step) {
        if (counter > step)
            continue;
        const auto &[event, approach] = controls[step];
        std::vector<Vec2f> points;
        if (pParty->pos.y < -300)
            points.emplace_back(64, -300); // Off the center platform's north edge.
        points.emplace_back(hallWestAisle, std::max(pParty->pos.y, -300.0f));
        points.emplace_back(hallWestAisle, approach.y);
        points.push_back(approach);
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, fmt::format("stair-control-{}", event), points, 70, true));
        const auto face = std::ranges::find_if(pIndoor->faces, [event](const BLVFace &candidate) {
            return candidate.eventId == event && candidate.Clickable() && std::abs(candidate.facePlane.normal.x) > 0.5f;
        });
        ASSERT_NE(face, pIndoor->faces.end());
        ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, face->boundingBox.center().xy()));
        journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
        game.pointMouseAtFace(face - pIndoor->faces.begin());
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_EQ(counter, step + 1);
        ASSERT_NO_FATAL_FAILURE(checkpoint(game, fmt::format("stair-control-{}-save", event)));
    }
    const auto raised = [] {
        return std::ranges::all_of(std::array{101, 103, 105, 107}, [](int id) {
            const auto door = std::ranges::find(pIndoor->doors, id, &BLVDoor::doorId);
            return door != pIndoor->doors.end() && door->state == DOOR_OPEN;
        });
    };
    for (int frame = 0; frame < 120 && !raised(); ++frame)
        game.tick();
    ASSERT_TRUE(raised());
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
}

static void enterBookAlcove(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(raiseBookStairs(game));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "hall-west-aisle", std::array<Vec2f, 1>{{{hallWestAisle, pParty->pos.y}}}, 70, true));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "raised-book-stairs", bookAlcoveRoute, 70, true));
    const auto door = std::ranges::find(pIndoor->doors, 3, &BLVDoor::doorId);
    ASSERT_NE(door, pIndoor->doors.end());
    if (door->state == DOOR_CLOSED) {
        ASSERT_EQ(pIndoor->faces[1756].eventId, 13);
        ASSERT_TRUE(pIndoor->faces[1756].Clickable());
        ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, {-64, 1792}));
        journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
        game.pointMouseAtFace(1756);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
    }
    for (int frame = 0; frame < 120 && door->state != DOOR_OPEN; ++frame)
        game.tick();
    ASSERT_EQ(door->state, DOOR_OPEN);
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "native-book-alcove-door", std::array<Vec2f, 1>{{{-120, 1792}}}, 70, true));
}

static void pointAtBookChest(EngineController &game) {
    const Vec3f target = pIndoor->faces[1784].boundingBox.center();
    ASSERT_EQ(pIndoor->faces[1784].eventId, 81);
    ASSERT_FALSE(pIndoor->faces[1784].attributes & FACE_IsInvisible);
    ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, target.xy()));
    journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    const int pitch = std::clamp<int>(std::lround(std::atan2(target.z - pParty->pos.z - pParty->eyeLevel,
        (target - pParty->pos).xy().length()) * 1024 / std::numbers::pi), -200, 200);
    for (int look = 0; look < 20 && std::abs(pParty->_viewPitch - pitch) > 32; ++look)
        journey_test::tap(game, keyboardActionMapping->keyFor(pParty->_viewPitch < pitch ? INPUT_ACTION_LOOK_UP : INPUT_ACTION_LOOK_DOWN));
    game.pointMouseAtFace(1784); // Visible rim. The central face 1790 is explicitly invisible in the original map.
}

static bool needsRest() {
    return std::ranges::any_of(pParty->pCharacters, [](const Character &member) { return member.health < member.GetMaxHealth() * 2 / 3; });
}

static void climbToEntrance(EngineController &game) {
    // From where the book route enters the hall.
    const std::array<Vec2f, 8> curve = {{{64, -768}, {64, -896}, {0, -1024}, {-128, -1152},
        {-288, -1280}, {-400, -1440}, {-576, -1600}, {-768, -1728}}};
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-winding-ramp", curve, 70, true));
    auto reverse = templeInterior;
    std::ranges::reverse(reverse);
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-stair-approach", std::span(reverse).subspan(2, 8), 70, true));
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-ascending-tower", ascendingTower, 25, true));
}

static void restOutsideTheTemple(EngineController &game) {
    // Leaves by the entrance door the party stands at, camps on the island and comes back in.
    ASSERT_FALSE(std::ranges::any_of(pParty->pCharacters, [](const Character &member) { return member.IsDead() || member.IsEradicated(); }))
        << "A member died in the temple. Rest doesn't raise the dead";
    ASSERT_NO_FATAL_FAILURE(templeDoor(game, false));
    ASSERT_NO_FATAL_FAILURE(camp(game));
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "temple-rested-save"));
    ASSERT_NO_FATAL_FAILURE(templeDoor(game, true));
}

static void acquireBook(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    ASSERT_EQ(count(book), 0);
    // The temple's first defenders meet the party at the foot of the entrance tower.
    const auto descent = std::span(templeInterior).first(10);
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-entrance", descent, 70, true));
    if (needsRest()) {
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-entrance-retreat", std::span(ascendingTower).subspan(1), 25, true));
        ASSERT_NO_FATAL_FAILURE(restOutsideTheTemple(game));
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-entrance", descent, 70, true));
    }
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-book-route", std::span(templeInterior).subspan(10), 70, true));
    if (needsRest()) { // The hall's guards are still ahead.
        ASSERT_NO_FATAL_FAILURE(climbToEntrance(game));
        ASSERT_NO_FATAL_FAILURE(restOutsideTheTemple(game));
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "temple-book-route", templeInterior, 70, true));
    }
    ASSERT_NO_FATAL_FAILURE(enterBookAlcove(game));
    ASSERT_NO_FATAL_FAILURE(pointAtBookChest(game));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    if (current_screen_type == SCREEN_GAME && !vChests[0].Trapped()) {
        // Native failed disarm fires the live trap and refuses the first open. Wait for its real effect, then retry.
        const auto traps = [] {
            return std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
                return sprite.uObjectDescID && sprite.spriteId >= SPRITE_TRAP_FIRE && sprite.spriteId <= SPRITE_TRAP_BODY;
            });
        };
        for (int frame = 0; frame < 256 && traps(); ++frame)
            game.tick();
        ASSERT_FALSE(traps());
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        ASSERT_NO_FATAL_FAILURE(pointAtBookChest(game));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_NE(pGUIWindow_CurrentChest, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentChest->chestId(), 0);
    auto entries = vChests[0].inventory.entries();
    const auto found = std::ranges::find_if(entries, [](auto entry) { return entry->itemId == book; });
    ASSERT_NE(found, entries.end());
    const auto entry = *found;
    const auto expected = captureMM8WorldItem(*entry, mm8::liveInventoryContext());
    auto owners = tapes.custom([] { return count(book); });
    const Pointi point = chestTable[vChests[0].chestTypeId].inventoryOffset + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    test.startTaping();
    game.tick(); // Record the book in the chest before transferring its owner.
    game.pressAndReleaseButton(BUTTON_LEFT, mm8ChestScreenPoint(point));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, book);
    const auto held = captureMM8WorldItem(pParty->pPickedItem, mm8::liveInventoryContext());
    EXPECT_EQ(std::memcmp(held.bytes().data(), expected.bytes().data(), MM8ItemRecord::byteSize), 0);
    journey_test::tap(game, PlatformKey::KEY_DIGIT_1);
    EXPECT_EQ(owners, tape(0, 1));
    test.stopTaping();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(count(book), 1);
    EXPECT_TRUE(vChests[0].inventory.entries(book).empty());
    journey_test::closeToGame(game);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    ASSERT_NO_FATAL_FAILURE(checkpoint(game, "book-acquired-save"));
}

static void returnToEntrance(EngineController &game) {
    // The hall's center platform has a 160-unit north edge. Ascend its real western side ramp first.
    const std::array<Vec2f, 5> hallRamp = {{{-448, -256}, {-448, -512}, {-256, -512}, {-64, -512}, {64, -512}}};
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-hall-side-ramp", hallRamp, 70, true));
    ASSERT_NO_FATAL_FAILURE(climbToEntrance(game));
}

static void returnToTown(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(returnThroughIslandPortals(game));
    const std::array<Vec2f, 5> toQuest = {{{10528, 4488}, {10528, 5500}, {12000, 5800}, {12508, 5800}, {12508, 6240}}};
    ASSERT_NO_FATAL_FAILURE(walkLeg(game, "return-quest-street", toQuest));
}

static void claim(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    ASSERT_EQ(count(book), 1);
    ASSERT_TRUE(pParty->_questBits[acquiredQuest]);
    openQuestHouse(game);
    auto owners = tapes.custom([] { return count(book); });
    auto quest = tapes.custom([] { return bool(pParty->_questBits[acceptedQuest]); });
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    const auto experienceValues = [] {
        std::vector<uint64_t> result;
        for (const Character &member : pParty->pCharacters)
            result.push_back(member.experience);
        return result;
    };
    auto experience = tapes.custom(experienceValues);
    const int64_t initialGold = pParty->GetGold();
    const auto initialExperience = experienceValues();
    auto rewardedExperience = initialExperience;
    for (auto &value : rewardedExperience)
        value += 750;
    test.startTaping();
    game.tick(); // Record the unclaimed balances before the native reward transaction.
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2);
    EXPECT_EQ(owners, tape(1, 0));
    EXPECT_EQ(quest, tape(false)); // Native map leave already cleared the accepted bit when the book was acquired.
    EXPECT_EQ(gold, tape(initialGold, initialGold + 500));
    EXPECT_EQ(experience, tape(initialExperience, rewardedExperience));
    test.stopTaping();
    EXPECT_EQ(pNPCStats->pNPCData[34].dialogue_2_evt_id, 0);
    journey_test::closeToGame(game);
}

static void healAilingMembers(EngineController &game) {
    if (std::ranges::none_of(pParty->pCharacters, ailing))
        return;
    ASSERT_NO_FATAL_FAILURE(walkStreets(game, "quest-street-to-temple", questStreetToTemple));
    ASSERT_NO_FATAL_FAILURE(waitForOpening(game, townTemple));
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, townTemple));
    if (currentHouseNpc == -1) {
        const auto priest = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(priest, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", priest - houseNpcs.begin()));
        game.tick();
    }
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        const Character &member = pParty->pCharacters[active];
        if (!ailing(member))
            continue;
        if (pParty->activeCharacterIndex() != active)
            journey_test::tap(game, static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + active));
        ASSERT_EQ(pParty->activeCharacterIndex(), active);
        const int64_t gold = pParty->GetGold();
        ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_TEMPLE_HEAL));
        game.tick(); // The healer's queued Escape returns to the main dialogue, where a digit selects the next member.
        EXPECT_LT(pParty->GetGold(), gold);
        EXPECT_FALSE(ailing(member));
        EXPECT_EQ(member.health, member.GetMaxHealth());
    }
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    auto toQuestStreet = questStreetToTemple;
    std::ranges::reverse(toQuestStreet);
    ASSERT_NO_FATAL_FAILURE(walkStreets(game, "temple-to-quest-street", toQuestStreet));
}

static void trainEarnedLevel(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0)
        journey_test::tap(game, PlatformKey::KEY_DIGIT_1); // The active member's own digit opens the character screen instead.
    ASSERT_NO_FATAL_FAILURE(waitForOpening(game, trainingHall));
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, trainingHall));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    const auto button = std::ranges::find(pDialogueWindow->vButtons, "HouseDialogue_Option0", &GUIButton::id);
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const std::string offer = (*button)->label;
    const auto end = offer.find_last_of("0123456789");
    ASSERT_NE(end, std::string::npos);
    const auto delimiter = offer.find_last_not_of("0123456789", end);
    ASSERT_NE(delimiter, std::string::npos);
    int price = 0;
    const auto parsed = std::from_chars(offer.data() + delimiter + 1, offer.data() + end + 1, price);
    ASSERT_EQ(parsed.ec, std::errc());
    ASSERT_GT(price, 0);
    ASSERT_GE(pParty->GetGold(), price);
    const int level = pParty->pCharacters[0].uLevel;
    const auto points = pParty->pCharacters[0].uSkillPoints;
    const auto xp = pParty->pCharacters[0].experience;
    const auto initialGold = pParty->GetGold();
    const auto before = pParty->GetPlayingTime();
    const auto civil = before.toCivilTime();
    const int minutes = (civil.hour < 5 ? 5 - civil.hour : 29 - civil.hour) * 60 - civil.minute;
    const auto expectedTime = before + Duration::fromMinutes(minutes + 4 * 60 + 7 * 24 * 60);
    auto levels = tapes.custom([] { return int(pParty->pCharacters[0].uLevel); });
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    auto experience = tapes.custom([] { return pParty->pCharacters[0].experience; });
    test.startTaping();
    game.tick(); // Record the earned level and quoted balance before paying for training.
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2); // Native training consumes a queued Escape before returning its next offer.
    EXPECT_EQ(levels, tape(level, level + 1));
    EXPECT_EQ(gold, tape(initialGold, initialGold - price));
    EXPECT_EQ(experience, tape(xp));
    test.stopTaping();
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, points + (level + 1) / 10 + 5);
    EXPECT_EQ(pParty->GetPlayingTime(), expectedTime);
    EXPECT_EQ(pParty->pCharacters[0].health, pParty->pCharacters[0].GetMaxHealth());
    journey_test::closeToGame(game);
}

} // namespace dungeon_journey_test

GAME_TEST(MM8DungeonJourney, MissingBookQuestOfferHasNoPaymentOrExperienceReward) {
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::acceptQuest(game, test, tapes));
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_BeginDungeon) {
    namespace dj = dungeon_journey_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto regional = journey_test::saved("quicksave0.mm8");
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(dj::expectLoaded(*regional));
    ASSERT_EQ(pParty->GetBankGold(), 9);
    ASSERT_NO_FATAL_FAILURE(dj::requireOrdinaryWorld());
    ASSERT_NO_FATAL_FAILURE(dj::recruitAvailableCompanions(game));
    ASSERT_NO_FATAL_FAILURE(dj::acceptQuest(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "quest-accepted-save"));
    ASSERT_NO_FATAL_FAILURE(dj::outbound(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dj::acquireBook(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dj::reverseLeg(game, "leave-book-alcove", dj::bookAlcoveRoute));
    ASSERT_NO_FATAL_FAILURE(dj::returnToEntrance(game));
    ASSERT_NO_FATAL_FAILURE(dj::templeDoor(game, false));
    ASSERT_TRUE(pParty->_questBits[dj::acquiredQuest]);
    ASSERT_FALSE(pParty->_questBits[dj::acceptedQuest]);
    ASSERT_EQ(dj::count(dj::book), 1);
    const auto inside = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto previousQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    engine->config->gameplay.QuickSavesCount.setValue(4);
    journey_test::tap(game, PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && engine->config->gameplay.QuickSavesCount.value() != 0; ++frame)
        game.tick();
    ASSERT_EQ(engine->config->gameplay.QuickSavesCount.value(), 0);
    EXPECT_TRUE(ufs->read("saves/quicksave0.mm8.bak").str() == previousQuick.str());
    const auto outside = journey_test::saved("quicksave0.mm8");
    ASSERT_FALSE(outside->indoors());
    ASSERT_NO_FATAL_FAILURE(dj::expectLoaded(*outside));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), inside.str());
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_ContinueDungeon) {
    namespace dj = dungeon_journey_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto outside = journey_test::saved("quicksave0.mm8");
    const auto retained = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(dj::expectLoaded(*outside));
    ASSERT_EQ(dj::count(dj::book), 1);
    const auto inside = journey_test::saved("save000.mm8");
    ASSERT_TRUE(inside->indoors());
    ASSERT_NE(inside->indoorDelta(), nullptr);
    ASSERT_NO_FATAL_FAILURE(dj::templeDoor(game, true));
    ASSERT_EQ(vChests.size(), inside->indoorDelta()->chests.size());
    for (size_t chest = 0; chest < vChests.size(); ++chest) {
        SCOPED_TRACE(chest);
        Chest_MM7 restored;
        captureMM8Chest(vChests[chest], mm8::liveInventoryContext(), &restored);
        EXPECT_EQ(std::memcmp(&restored, &inside->indoorDelta()->chests[chest], sizeof(restored)), 0);
    }
    EXPECT_TRUE(vChests[0].inventory.entries(dj::book).empty());
    ASSERT_EQ(dj::count(dj::book), 1);
    ASSERT_NO_FATAL_FAILURE(dj::templeDoor(game, false));
    ASSERT_NO_FATAL_FAILURE(dj::camp(game)); // Recover naturally after the live dungeon before the outdoor return.
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "rested-for-return-save"));
    ASSERT_NO_FATAL_FAILURE(dj::returnToTown(game));
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "returned-quest-item-save"));
    ASSERT_NO_FATAL_FAILURE(dj::claim(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "quest-reward-save"));
    ASSERT_NO_FATAL_FAILURE(dj::healAilingMembers(game));
    ASSERT_NO_FATAL_FAILURE(dj::trainEarnedLevel(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "earned-training-save"));
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), retained.str());
    const auto completed = journey_test::saved("save000.mm8");
    EXPECT_TRUE(completed->mapDeltas().contains("d05.dlv"));
    EXPECT_TRUE(completed->mapDeltas().contains("out01.ddm"));
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_VerifyDungeon) {
    namespace dj = dungeon_journey_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto finalBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto completed = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dj::expectLoaded(*completed));
    ASSERT_EQ(dj::count(dj::book), 0);
    ASSERT_TRUE(pParty->_questBits[dj::acquiredQuest]);
    ASSERT_FALSE(pParty->_questBits[dj::acceptedQuest]);
    auto gold = tapes.custom([] { return pParty->GetGold(); });
    const auto experienceValues = [] {
        std::vector<uint64_t> result;
        for (const Character &member : pParty->pCharacters)
            result.push_back(member.experience);
        return result;
    };
    auto experience = tapes.custom(experienceValues);
    const auto initialGold = pParty->GetGold();
    const auto initialExperience = experienceValues();
    test.startTaping();
    game.tick(); // Include house entry, the remaining information topic and exit in the no-repeat check.
    dj::openQuestHouse(game);
    ASSERT_EQ(pNPCStats->pNPCData[34].dialogue_2_evt_id, 0);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    journey_test::closeToGame(game);
    EXPECT_EQ(gold, tape(initialGold));
    EXPECT_EQ(experience, tape(initialExperience));
    test.stopTaping();
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), finalBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    ASSERT_NO_FATAL_FAILURE(dj::requireOrdinaryWorld());
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_CaptureRetainedJourney) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_DUNGEON_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    loadClassProfile(game, "save000.mm8");
    const auto expectLaunchScales = [&] {
        if (const char *value = std::getenv("MM8_DUNGEON_EXPECT_WORLD_SCALE"))
            EXPECT_EQ(engine->config->graphics.WorldTextureScale.value(), fromString<int>(value));
        if (const char *value = std::getenv("MM8_DUNGEON_EXPECT_SPRITE_SCALE"))
            EXPECT_EQ(engine->config->graphics.SpriteScale.value(), fromString<int>(value));
    };
    expectLaunchScales();
    const auto capture = [&](std::string_view suffix) {
        const std::string path = fmt::format("{}-{}.png", stem, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    capture("world");
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        if (!pParty->pCharacters[active].CanAct()) {
            ::testing::Test::RecordProperty(fmt::format("inventory_omitted_{}", active), "native incapacitated inventory refusal");
            continue;
        }
        game.goToInventory(active);
        game.moveMouse({620, 460});
        game.tick();
        capture(fmt::format("member-{}", active + 1));
        journey_test::closeToGame(game);
    }
    expectLaunchScales(); // Loading and drawing must retain the session override until normal shutdown.
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), before.str());
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_InspectRetainedStairs) {
    namespace dj = dungeon_journey_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    ASSERT_EQ(dj::count(dj::book), 0);
    ASSERT_NO_FATAL_FAILURE(dj::requireOrdinaryWorld());
    for (int x : {-448, -352, -288, -224, -160, 64}) {
        int sector = 1;
        int face = -1;
        const float floor = GetIndoorFloorZ(Vec3f(x, 1344, pParty->radius), &sector, &face);
        std::printf("Retained stair floor x=%d floor=%.1f face=%d sector=%d\n", x, floor, face, sector);
    }
    for (int face : {3544, 3543, 3542, 3541}) {
        const BLVFace &floor = pIndoor->faces[face];
        std::printf("Retained stair face=%d height=%.1f sector=%d listed=%d\n", face,
            pIndoor->vertices[floor.vertexIds[0]].z, floor.sectorId,
            std::ranges::find(pIndoor->sectors[1].floorIds, face) != pIndoor->sectors[1].floorIds.end());
    }
    ASSERT_NO_FATAL_FAILURE(dj::enterBookAlcove(game));
    EXPECT_GE(pParty->pos.z, 160);
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "retained-book-platform-save"));
    ASSERT_NO_FATAL_FAILURE(dj::pointAtBookChest(game));
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "retained-stair-probe-save"));
}

GAME_TEST(MM8DungeonJourneyProfile, DISABLED_InspectRetainedReturn) {
    namespace dj = dungeon_journey_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    ASSERT_EQ(dj::count(dj::book), 1);
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    ASSERT_NO_FATAL_FAILURE(dj::requireOrdinaryWorld());
    ASSERT_NO_FATAL_FAILURE(dj::returnToEntrance(game));
    ASSERT_NO_FATAL_FAILURE(dj::templeDoor(game, false));
    ASSERT_TRUE(pParty->_questBits[dj::acquiredQuest]);
    ASSERT_FALSE(pParty->_questBits[dj::acceptedQuest]);
    ASSERT_EQ(dj::count(dj::book), 1);
    ASSERT_NO_FATAL_FAILURE(dj::checkpoint(game, "retained-return-probe-save"));
}
