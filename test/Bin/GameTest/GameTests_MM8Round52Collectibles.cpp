#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIDialogues.h"
#include "GUI/UI/UIHouses.h"

#include "Io/Mouse.h"

#include "Library/Lod/LodReader.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

#include "MM8ClassPackTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8NpcScriptTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

struct TopicPlacement {
    int npc = 0;
    int slot = 0;
    int topic = 0;
};

struct DecorationPlacement {
    std::string map;
    int decoration = 0;
    std::string name;
    int event = 0;
};

static void startCollectibleRun(EngineController &game) {
    // A new party past the island greeting, with monsters out of the way of the walk-ups.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
}

static void reloadGlobalEvents() {
    MM7_LoadLods();
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
}

static std::vector<TopicPlacement> topicPlacements(const std::function<bool(int topic)> &wanted) {
    // Every NPC topic slot the game currently holds whose topic passes the filter, in NPC order.
    std::vector<TopicPlacement> result;
    for (int npc = 1; npc < std::ssize(pNPCStats->pNPCData); ++npc) {
        const NPCData &data = pNPCStats->pNPCData[npc];
        const std::array<unsigned int, 6> slots = {data.dialogue_1_evt_id, data.dialogue_2_evt_id, data.dialogue_3_evt_id,
            data.dialogue_4_evt_id, data.dialogue_5_evt_id, data.dialogue_6_evt_id};
        for (int slot = 0; slot < 6; ++slot)
            if (slots[slot] > 0 && slots[slot] < pNPCTopics.size() && wanted(slots[slot]))
                result.push_back({npc, slot, static_cast<int>(slots[slot])});
    }
    return result;
}

static std::function<bool(int)> titled(std::string_view title) {
    return [title](int topic) { return pNPCTopics[topic].pTopic == title; };
}

static DialogueId scriptedLine(int slot) {
    return static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot);
}

static bool offersLine(DialogueId line) {
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [line](const GUIButton *button) {
        return button->msg_param == std::to_underlying(line);
    });
}

static void visitNpc(EngineController &game, int npc) {
    // Walks through the door of the NPC's house and turns to them.
    static const auto doors = npc_script_test::houseDoors();
    const HouseId house = pNPCStats->pNPCData[npc].house;
    ASSERT_TRUE(doors.contains(house)) << std::to_underlying(house);
    ASSERT_NO_FATAL_FAILURE(npc_script_test::enterThroughItsDoor(game, house, doors.at(house)));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

static void giveItems(ItemId item, int count) {
    for (int i = 0; i < count; ++i)
        ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(Item(item))); // The goods the party brings along.
}

static void dropCarried(ItemId first, ItemId last) {
    // Leaves every item in the range behind, so a script that takes one only finds what the test hands over.
    for (Character &character : pParty->pCharacters)
        for (ItemId item = first; item <= last; item = static_cast<ItemId>(std::to_underlying(item) + 1))
            while (InventoryEntry entry = character.inventory.find(item))
                character.inventory.take(entry);
}

static int64_t mapItems() {
    return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID != 0 && object.containing_item.itemId != ITEM_NULL;
    });
}

static std::vector<DecorationPlacement> placedDecorations(const std::function<bool(const std::string &map, const std::string &name, int event)> &wanted) {
    // Every decoration the shipped map files place that passes the filter, read from the maps as they ship.
    std::vector<DecorationPlacement> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".blv") && !file.ends_with(".odm"))
            continue;
        const Blob entry = pGames_LOD->read(file);
        const auto collect = [&](const auto &location) {
            for (size_t i = 0; i < location->decorations.size(); ++i) {
                const auto &name = location->decorationNames[i];
                const std::string text(name.data(), std::find(name.begin(), name.end(), '\0'));
                const int event = location->decorations[i].uEventID;
                if (wanted(file, text, event))
                    result.push_back({file, static_cast<int>(i), text, event});
            }
        };
        if (file.ends_with(".blv")) {
            auto base = std::make_unique<IndoorLocation_MM8>();
            decodeMM8IndoorBase(entry, base.get());
            collect(base);
        } else {
            auto base = std::make_unique<OutdoorLocation_MM8>();
            decodeMM8OutdoorBase(entry, base.get());
            collect(base);
        }
    }
    return result;
}

static bool pointAtOutdoorDecorationPixel(EngineController &game, const std::function<bool(Pointi)> &canClick) {
    // A scaled sprite can place its opaque pixels outside the cross around its authored center.
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    if (viewport == pPrimaryWindow->vButtons.end())
        return false;
    const Recti area = (*viewport)->rect;
    for (int y = area.y + 4; y < area.y + area.h; y += 8) {
        for (int x = area.x + 4; x < area.x + area.w; x += 8) {
            const Pointi pixel(x, y);
            if (!canClick(pixel))
                continue;
            game.moveMouse(pixel);
            game.tick();
            if (canClick(mouse->position()))
                return true;
        }
    }
    return false;
}

static void clickPlacedDecoration(EngineController &game, int decoration) {
    const Pid target = Pid::decoration(decoration);
    const auto &config = engine->config->gameplay;
    auto *spriteFilter = config.FixDecorationInteractionObstruction.value() ? &vis_decoration_noevent_filter : &vis_anything_filter;
    const auto canClick = [&](Pointi pixel) {
        const Vis_PIDAndDepth pick = engine->PickMouse(config.RangedAttackDepth.value(), pixel.x, pixel.y, spriteFilter, &vis_face_filter);
        return pick.pid == target && pick.depth < config.MouseInteractionDepth.value();
    };
    const Vec3f position = pLevelDecorations[decoration].vPosition;
    const Vec3f middle = position + Vec3f(0, 0, pDecorationTable->decoration(pLevelDecorations[decoration].uDecorationDescID)->uDecorationHeight / 2.0f);
    for (float distance : {250.0f, 150.0f, 400.0f}) {
        for (int direction = 0; direction < 8; ++direction) {
            const float angle = direction * std::numbers::pi_v<float> / 4;
            const Vec2f side(std::cos(angle), std::sin(angle));
            Vec3f stand(position.x + side.x * distance, position.y + side.y * distance, position.z);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                int sector = 0;
                int face = -1;
                const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &face);
                if (!sector || face == -1 || floor <= -29000)
                    continue;
                stand.z = floor + 1;
            }
            const int yaw = std::lround(std::atan2(-side.y, -side.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            pParty->velocity = Vec3f();
            const Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel); // Where the ground put the party.
            const int pitch = std::clamp<int>(std::lround(std::atan2(middle.z - eye.z, (middle.xy() - eye.xy()).length()) *
                180 / std::numbers::pi), -40, 40);
            game.teleportTo(engine->_currentLoadedMapId, pParty->pos, yaw, pitch);
            pParty->velocity = Vec3f();
            bool aimed = false;
            try {
                game.pointMouseAtDecoration(decoration);
                aimed = canClick(mouse->position());
            } catch (const Exception &) {
            }
            if (!aimed && (uCurrentlyLoadedLevelType != LEVEL_OUTDOOR || !pointAtOutdoorDecorationPixel(game, canClick)))
                continue;
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return;
        }
    }
    throw Exception("Decoration {} on {} can't be clicked from any side", decoration, pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static void arriveAt(EngineController &game, const std::string &map) {
    if (pMapTable->pInfos[engine->_currentLoadedMapId].fileName == map)
        return;
    if (map.ends_with(".odm")) {
        game.goToGame();
        game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
        game.goToGame();
    } else {
        ASSERT_NO_FATAL_FAILURE(npc_script_test::arriveOn(game, map));
    }
}

GAME_TEST(MM8Collectibles, EveryToberskTraderBuysItsGoodAtTheDaysPriceAndRefusesWhenThePartyHasNone) {
    // Each Tobersk trader buys one trade good for the price of the day of the week, and asks again only when the party
    // brings another load.
    struct Good {
        ItemId item;
        std::array<int, 7> price; // By day of the week, from the first day of the game.
    };
    const std::map<int, Good> goods = {
        {251, {static_cast<ItemId>(645), {557, 589, 511, 577, 513, 544, 511}}},
        {253, {static_cast<ItemId>(643), {261, 286, 237, 255, 294, 273, 244}}},
        {255, {static_cast<ItemId>(644), {394, 341, 351, 337, 373, 355, 386}}},
        {257, {static_cast<ItemId>(648), {2234, 2267, 2250, 2291, 2244, 2285, 2273}}},
        {259, {static_cast<ItemId>(646), {1761, 1786, 1637, 1655, 1794, 1773, 1744}}},
        {261, {static_cast<ItemId>(647), {1994, 2041, 2051, 2037, 1973, 1955, 2086}}},
        {263, {static_cast<ItemId>(651), {8234, 8267, 8250, 8291, 8244, 8285, 8273}}},
        {265, {static_cast<ItemId>(649), {6261, 6286, 6237, 6255, 6294, 6273, 6244}}},
        {267, {static_cast<ItemId>(650), {7294, 7241, 7251, 7237, 7273, 7255, 7286}}},
    };
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
    const std::vector<TopicPlacement> traders = topicPlacements([](int topic) { return pNPCTopics[topic].pTopic.starts_with("Sell "); });
    std::vector<int> sold;
    for (const TopicPlacement &trader : traders)
        sold.push_back(trader.topic);
    EXPECT_EQ(sold, std::vector<int>({251, 253, 255, 257, 259, 261, 263, 265, 267}));

    for (const TopicPlacement &trader : traders) {
        SCOPED_TRACE(trader.topic);
        ASSERT_TRUE(goods.contains(trader.topic));
        const Good &good = goods.at(trader.topic);
        ASSERT_NO_FATAL_FAILURE(visitNpc(game, trader.npc));
        ASSERT_NO_FATAL_FAILURE(giveItems(good.item, 1));
        const int price = good.price[pParty->GetPlayingTime().toDays() % 7];
        auto goldTape = tapes.gold();
        auto goodTape = tapes.totalItemCount(good.item);
        test.startTaping();
        game.tick();
        pack_test::pressHouseDialogue(game, scriptedLine(trader.slot));
        pack_test::pressHouseDialogue(game, scriptedLine(trader.slot));
        test.stopTaping();
        EXPECT_EQ(goldTape.size(), 2);
        EXPECT_EQ(goldTape.delta(), price);
        EXPECT_EQ(goodTape, tape(1, 0));
        game.goToGame();
    }
}

GAME_TEST(MM8Collectibles, WyvernHornBuyerPaysForEveryHornUntilThePartyHasNone) {
    // The Wyvern Horn buyer's topic promised 1500 gold per horn, but its script paid 500. The buyer pays for each horn
    // the party brings and refuses when it has none left.
    constexpr ItemId wyvernHorn = static_cast<ItemId>(640);
    auto &config = engine->config->gameplay;
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT({
        engine->config->debug.NoActors.setValue(noActors);
        engine->config->debug.NoDamage.setValue(noDamage);
        config.FixMM8WyvernHornPrice.setValue(true);
        reloadGlobalEvents();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8WyvernHornPrice.setValue(fixed);
        reloadGlobalEvents();
        ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
        const std::vector<TopicPlacement> buyers = topicPlacements([](int topic) { return topic == 243; });
        ASSERT_EQ(buyers.size(), 1);
        const TopicPlacement &buyer = buyers.front();
        ASSERT_NO_FATAL_FAILURE(visitNpc(game, buyer.npc));
        ASSERT_NO_FATAL_FAILURE(giveItems(wyvernHorn, 2));
        auto goldTape = tapes.gold();
        auto hornTape = tapes.totalItemCount(wyvernHorn);
        test.startTaping();
        game.tick();
        for (int ask = 0; ask < 3; ++ask)
            pack_test::pressHouseDialogue(game, scriptedLine(buyer.slot));
        test.stopTaping();
        EXPECT_EQ(goldTape.size(), 3);
        EXPECT_EQ(goldTape.delta(), fixed ? 3000 : 1000);
        EXPECT_EQ(hornTape, tape(2, 1, 0));
    }
}

struct Delivery {
    std::string_view title;
    std::vector<int> topics;
    int giver;
    std::vector<int> giverSlots;
    ItemId item;
    int experience;
    int bonus;
    QuestBit done;
};

static void deliverToEveryPatient(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                  CharacterTapeRecorder &charTapes, const Delivery &delivery) {
    // Takes the quest, then brings each patient one cure and asks again.
    const std::vector<TopicPlacement> patients = topicPlacements(titled(delivery.title));
    std::vector<int> topics;
    for (const TopicPlacement &patient : patients)
        topics.push_back(patient.topic);
    std::ranges::sort(topics);
    ASSERT_EQ(topics, delivery.topics);

    ASSERT_NO_FATAL_FAILURE(visitNpc(game, patients.front().npc));
    EXPECT_FALSE(offersLine(scriptedLine(patients.front().slot))); // No patient asks before the quest is taken.
    game.goToGame();

    ASSERT_NO_FATAL_FAILURE(visitNpc(game, delivery.giver));
    for (int slot : delivery.giverSlots)
        pack_test::pressHouseDialogue(game, scriptedLine(slot));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(giveItems(delivery.item, 3)); // The quest hands over three, the rest the party finds.

    for (size_t i = 0; i < patients.size(); ++i) {
        const TopicPlacement &patient = patients[i];
        SCOPED_TRACE(patient.topic);
        const bool last = i + 1 == patients.size();
        ASSERT_NO_FATAL_FAILURE(visitNpc(game, patient.npc));
        const int cures = 6 - static_cast<int>(i);
        auto experienceTape = charTapes.experience(0);
        auto cureTape = tapes.totalItemCount(delivery.item);
        auto doneTape = tapes.questBit(delivery.done);
        test.startTaping();
        game.tick();
        pack_test::pressHouseDialogue(game, scriptedLine(patient.slot));
        pack_test::pressHouseDialogue(game, scriptedLine(patient.slot));
        test.stopTaping();
        EXPECT_EQ(experienceTape.size(), 2);
        EXPECT_EQ(experienceTape.delta(), delivery.experience + (last ? delivery.bonus : 0));
        EXPECT_EQ(cureTape, tape(cures, cures - 1));
        EXPECT_EQ(doneTape, last ? tape(false, true) : tape(false));
        game.goToGame();
    }
}

GAME_TEST(MM8Collectibles, EveryYellowFeverPatientTakesOneCureOnceAndTheLastEndsTheOutbreak) {
    // Each Yellow Fever patient on the island takes one Cure Disease scroll once the quest is taken, pays experience for
    // it and turns the party away after. The sixth cure ends the outbreak and pays a bonus.
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
    // The quest giver's first topic explains the outbreak, and the second hands over the quest and three scrolls.
    ASSERT_NO_FATAL_FAILURE(deliverToEveryPatient(game, test, tapes, charTapes,
        {"Yellow Fever", {290, 291, 292, 293, 294, 295}, 78, {0, 0}, static_cast<ItemId>(373), 250, 1500, static_cast<QuestBit>(108)}));
}

GAME_TEST(MM8Collectibles, EveryFireResistancePatientTakesOnePotionOnceAndTheLastEndsTheRequest) {
    // Each patient asking for a Fire Resistance potion takes one once the request is taken, pays experience for it and
    // turns the party away after. The sixth potion ends the request and pays a bonus.
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
    ASSERT_NO_FATAL_FAILURE(deliverToEveryPatient(game, test, tapes, charTapes,
        {"Fire Resistance Potion", {571, 572, 573, 574, 575, 576}, 186, {1}, static_cast<ItemId>(256), 1000, 1500, static_cast<QuestBit>(149)}));
}

GAME_TEST(MM8Collectibles, EveryFruitBowlGivesOneAppleAndEmptiesAndNoMapPlacesACask) {
    // Each fruit bowl in MM8's dungeons hands the party one green apple and is gone after. The cask decoration is named
    // "null" like the first decoration rows, and a map's "null" resolves to the first one, so no map can place a cask.
    constexpr ItemId greenApple = static_cast<ItemId>(655);
    constexpr DecorationId fruitBowl = static_cast<DecorationId>(195);
    constexpr DecorationId cask = static_cast<DecorationId>(198);
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
    const std::vector<DecorationPlacement> bowls = placedDecorations([=](const std::string &, const std::string &name, int event) {
        return pDecorationTable->decorationId(name) == fruitBowl && event == 0;
    });
    const std::vector<DecorationPlacement> casks = placedDecorations([=](const std::string &, const std::string &name, int) {
        return pDecorationTable->decorationId(name) == cask;
    });
    std::vector<std::string> bowlMaps;
    for (const DecorationPlacement &bowl : bowls)
        bowlMaps.push_back(bowl.map);
    std::ranges::sort(bowlMaps);
    EXPECT_EQ(bowlMaps, std::vector<std::string>({"d31.blv", "d31.blv", "d31.blv", "d41.blv"}));
    EXPECT_TRUE(casks.empty());

    for (const DecorationPlacement &bowl : bowls) {
        SCOPED_TRACE(fmt::format("{} {}", bowl.map, bowl.decoration));
        ASSERT_NO_FATAL_FAILURE(arriveAt(game, bowl.map));
        ASSERT_EQ(decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[bowl.decoration].eventVarId]), 287);
        auto appleTape = tapes.totalItemCount(greenApple);
        auto goneTape = tapes.custom([=] { return static_cast<bool>(pLevelDecorations[bowl.decoration].uFlags & LEVEL_DECORATION_INVISIBLE); });
        test.startTaping();
        game.tick();
        clickPlacedDecoration(game, bowl.decoration);
        EXPECT_THROW(clickPlacedDecoration(game, bowl.decoration), Exception); // An emptied bowl can't be pointed at.
        test.stopTaping();
        EXPECT_EQ(appleTape.size(), 2);
        EXPECT_EQ(appleTape.delta(), 1);
        EXPECT_EQ(goneTape, tape(false, true));
    }
}

GAME_TEST(MM8Collectibles, EveryTreeAndPlantWithAnEventGivesWhatItHoldsAndRefusesTheRepeat) {
    // Every tree and plant that runs an event on the outdoor maps gives what it holds once its condition is met, and
    // turns the party away when it has nothing more to give.
    enum class Plant { Stash, PotionForBottle, GemTrade, Scroll };
    struct Expected {
        Plant kind;
        int rank = 0; // Perception a stash asks for.
        QuestBit bit = QuestBit();
    };
    const std::map<std::pair<std::string, int>, Expected> expected = {
        {{"out01.odm", 494}, {Plant::Stash, 3, static_cast<QuestBit>(270)}},
        {{"out01.odm", 495}, {Plant::Stash, 5, static_cast<QuestBit>(271)}},
        {{"out02.odm", 490}, {Plant::PotionForBottle}},
        {{"out02.odm", 495}, {Plant::Stash, 3, static_cast<QuestBit>(272)}},
        {{"out03.odm", 495}, {Plant::Stash, 5, static_cast<QuestBit>(276)}},
        {{"out03.odm", 496}, {Plant::Stash, 7, static_cast<QuestBit>(275)}},
        {{"out04.odm", 494}, {Plant::Stash, 3, static_cast<QuestBit>(278)}},
        {{"out07.odm", 455}, {Plant::GemTrade}},
        {{"out13.odm", 454}, {Plant::Scroll, 0, static_cast<QuestBit>(285)}},
        {{"out13.odm", 494}, {Plant::PotionForBottle}},
    };
    constexpr ItemId potionBottle = static_cast<ItemId>(220);
    constexpr ItemId catalyst = static_cast<ItemId>(221);
    constexpr ItemId cureWounds = static_cast<ItemId>(222);
    constexpr ItemId rejuvenation = static_cast<ItemId>(271);
    constexpr ItemId zircon = static_cast<ItemId>(177);
    constexpr ItemId citrine = static_cast<ItemId>(179);
    constexpr ItemId amethyst = static_cast<ItemId>(181);
    constexpr ItemId diamond = static_cast<ItemId>(186);
    constexpr ItemId telekinesis = static_cast<ItemId>(341);
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage));
    ASSERT_NO_FATAL_FAILURE(startCollectibleRun(game));
    const std::vector<DecorationPlacement> plants = placedDecorations([](const std::string &map, const std::string &name, int event) {
        if (!map.ends_with(".odm") || event == 0 || !(ascii::noCaseStartsWith(name, "tree") || ascii::noCaseStartsWith(name, "plant")))
            return false;
        const EvtProgram program = npc_script_test::loadEvents(map.substr(0, map.size() - 4) + ".evt");
        return program.hasEvent(event) && std::ranges::none_of(program.function(event), [](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_OpenChest;
        });
    });
    std::vector<std::pair<std::string, int>> found;
    for (const DecorationPlacement &plant : plants)
        found.emplace_back(plant.map, plant.event);
    std::ranges::sort(found);
    std::vector<std::pair<std::string, int>> keys;
    for (const auto &[key, value] : expected)
        keys.push_back(key);
    EXPECT_EQ(found, keys);

    Character &hero = pParty->pCharacters[0];
    for (const DecorationPlacement &plant : plants) {
        SCOPED_TRACE(fmt::format("{} {}", plant.map, plant.event));
        ASSERT_TRUE(expected.contains({plant.map, plant.event}));
        const Expected &want = expected.at({plant.map, plant.event});
        ASSERT_NO_FATAL_FAILURE(arriveAt(game, plant.map));
        ASSERT_EQ(pLevelDecorations[plant.decoration].uEventID, plant.event);
        switch (want.kind) {
        case Plant::Stash: {
            auto rewardTape = tapes.custom([] { return mapItems(); });
            auto bitTape = tapes.questBit(want.bit);
            hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(want.rank - 1, MASTERY_NOVICE));
            test.startTaping();
            game.tick();
            clickPlacedDecoration(game, plant.decoration);
            hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(want.rank, MASTERY_NOVICE));
            clickPlacedDecoration(game, plant.decoration);
            clickPlacedDecoration(game, plant.decoration);
            test.stopTaping();
            EXPECT_EQ(rewardTape.size(), 2);
            EXPECT_EQ(rewardTape.delta(), 1);
            EXPECT_EQ(bitTape, tape(false, true));
            break;
        }
        case Plant::PotionForBottle: {
            dropCarried(catalyst, rejuvenation);
            auto potionTape = tapes.totalItemCount(cureWounds);
            auto bottleTape = tapes.totalItemCount(potionBottle);
            test.startTaping();
            game.tick();
            clickPlacedDecoration(game, plant.decoration);
            ASSERT_NO_FATAL_FAILURE(giveItems(cureWounds, 1));
            clickPlacedDecoration(game, plant.decoration);
            clickPlacedDecoration(game, plant.decoration);
            test.stopTaping();
            EXPECT_EQ(potionTape, tape(0, 1, 0));
            EXPECT_EQ(bottleTape.delta(), 1);
            EXPECT_EQ(bottleTape.size(), 2);
            break;
        }
        case Plant::GemTrade: {
            dropCarried(zircon, diamond);
            auto zirconTape = tapes.totalItemCount(zircon);
            auto citrineTape = tapes.totalItemCount(citrine);
            auto amethystTape = tapes.totalItemCount(amethyst);
            test.startTaping();
            game.tick();
            clickPlacedDecoration(game, plant.decoration);
            ASSERT_NO_FATAL_FAILURE(giveItems(zircon, 1));
            clickPlacedDecoration(game, plant.decoration);
            clickPlacedDecoration(game, plant.decoration);
            test.stopTaping();
            EXPECT_EQ(zirconTape, tape(0, 1, 0));
            EXPECT_EQ(citrineTape, tape(0, 1, 0));
            EXPECT_EQ(amethystTape, tape(0, 1));
            break;
        }
        case Plant::Scroll: {
            auto scrollTape = tapes.totalItemCount(telekinesis);
            auto bitTape = tapes.questBit(want.bit);
            test.startTaping();
            game.tick();
            clickPlacedDecoration(game, plant.decoration);
            clickPlacedDecoration(game, plant.decoration);
            test.stopTaping();
            EXPECT_EQ(scrollTape, tape(0, 1));
            EXPECT_EQ(bitTape, tape(false, true));
            break;
        }
        }
    }
}
