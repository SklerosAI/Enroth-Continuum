#include <algorithm>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Core/Time/Time.h"

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Party.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/UIHouseEnums.h"
#include "GUI/UI/UIHouses.h"

#include "Media/MediaPlayer.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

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

static std::string itemBytes(const Item &item) {
    const auto raw = captureMM8WorldItem(item, engine->_mm8SessionResources->view().inventory);
    return std::string(reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size());
}

static std::vector<std::string> inspectionOwners() {
    std::vector<std::string> result;
    result.push_back(fmt::format("focus:{} held:", pParty->activeCharacterIndex()) + itemBytes(pParty->pPickedItem));
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        std::string value = fmt::format("{}:{}:{}:{}:{}:{}:{}:{}", roster, binding.instanceId, binding.definitionId,
            binding.definitionVersion, binding.rosterIndex, body.health, body.mana, body.experience);
        for (int record = 0; record < body.inventory.capacity(); ++record) {
            const auto entry = body.inventory.entry(record);
            if (entry) {
                const auto rect = entry.geometry();
                value += fmt::format("{}:{}:{}:{}:{}:{}:{}:", record, std::to_underlying(entry.zone()),
                    std::to_underlying(entry.slot()), rect.x, rect.y, rect.w, rect.h) + itemBytes(*entry);
            } else {
                value += fmt::format("{}:vacant:", record) + itemBytes(body.inventory.vacantItem(record));
            }
        }
        result.push_back(std::move(value));
    }
    return result;
}

static std::vector<std::string> inspectedStock(HouseId house) {
    std::vector<std::string> result;
    for (const auto &bank : {pParty->standartItemsInShops[house], pParty->specialItemsInShops[house]})
        for (const Item &item : bank)
            result.push_back(itemBytes(item));
    return result;
}

static void enterDialogueShop(EngineController &game, HouseId house) {
    pack_test::enterOutdoorHouse(game, "out01.odm", house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).type, HOUSE_PROPRIETOR);
}

static void checkExitFlip(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const bool previous = engine->config->settings.FlipOnExit.value();
    ScopeGuard restore([&] { engine->config->settings.FlipOnExit.setValue(previous); });
    for (bool flip : {false, true}) {
        SCOPED_TRACE(flip);
        engine->config->settings.FlipOnExit.setValue(flip);
        ASSERT_NO_FATAL_FAILURE(enterTempleWithSpace(game));
        auto yaw = tapes.custom([] { return pParty->_viewYaw; });
        auto camera = tapes.custom([] { return pCamera3D->_viewYaw; });
        auto owners = tapes.custom(inspectionOwners);
        auto gold = tapes.gold();
        auto screens = tapes.screen();
        auto paused = tapes.custom([] { return gameTimer->isPaused(); });
        auto movie = tapes.custom([] { return pMovie_Track != nullptr; });
        const int before = pParty->_viewYaw;
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_ESCAPE));
        game.tick(2);
        test.stopTaping();
        const int after = flip ? ((before + 1024) & 2047) : before;
        if (flip) {
            EXPECT_EQ(yaw, tape(before, after));
            EXPECT_EQ(camera.back(), after);
        } else {
            EXPECT_EQ(yaw, tape(before));
        }
        EXPECT_EQ(owners, tape(owners.front()));
        EXPECT_EQ(gold, tape(gold.front()));
        EXPECT_EQ(screens, tape(SCREEN_HOUSE, SCREEN_GAME));
        EXPECT_EQ(paused, tape(true, false));
        EXPECT_EQ(movie, tape(true, false));
    }
}

static void checkShopVisitSpeech(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                 const TestMultiTape<SoundId> &sounds) {
    auto popup = tapes.titleLines();
    // Gold and Merchant are declared quote prerequisites. All stock inspection and purchases use ordinary input.
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    currentLocationInfo().reputation = 0;
    for (int number : {29, 42}) {
        const HouseId house = static_cast<HouseId>(number);
        const bool alchemy = number == 42;
        const auto room = houseAnimation(houseTable[house].uAnimationID);
        ASSERT_EQ(room.uBuildingType, alchemy ? HOUSE_TYPE_ALCHEMY_SHOP : HOUSE_TYPE_MAGIC_SHOP);
        ASSERT_GT(room.uRoomSoundId, 0);
        const int baseSound = 30000 + 100 * room.uRoomSoundId;
        for (int visit = 0; visit < 4; ++visit) {
            SCOPED_TRACE(fmt::format("house={} visit={} room={} type={}", number, visit,
                houseTable[house].uAnimationID, std::to_underlying(room.uBuildingType)));
            pParty->SetGold(visit == 1 ? 10001 : 10000);
            ASSERT_NO_FATAL_FAILURE(enterDialogueShop(game, house));
            ASSERT_LE(pParty->PartyTimes.shopBanTimes[house], pParty->GetPlayingTime());
            ASSERT_EQ(pParty->activeCharacterIndex(), 0);
            if (visit == 2) {
                game.pressGuiButton("HouseDialogue_Option0");
                game.tick();
                const int slot = alchemy ? 6 : 0;
                const Item item = pParty->standartItemsInShops[house][slot];
                ASSERT_NE(item.itemId, ITEM_NULL);
                const auto icon = shop_ui_items_in_store[slot];
                ASSERT_NE(icon, nullptr);
                const Pointi point = alchemy ? Pointi(40, 300) : Pointi(40, std::clamp(152 - icon->height() / 2, 8, 152));
                auto owners = tapes.custom(inspectionOwners);
                auto stock = tapes.custom([house] { return inspectedStock(house); });
                auto gold = tapes.gold();
                const size_t popupStart = popup.size();
                test.startTaping();
                game.moveMouse(point);
                game.tick();
                game.pressButton(BUTTON_RIGHT, point);
                game.tick(2);
                game.releaseButton(BUTTON_RIGHT, point);
                game.tick();
                test.stopTaping();
                EXPECT_EQ(owners, tape(owners.front()));
                EXPECT_EQ(stock, tape(stock.front()));
                EXPECT_EQ(gold, tape(10000));
                bool sawTitle = false;
                for (size_t frame = popupStart; frame < popup.size(); ++frame)
                    sawTitle |= popup[frame].contains([&item](const DrawnLine &line) { return line.text == item.GetDisplayName(); });
                EXPECT_TRUE(sawTitle);
                const int price = PriceCalculator::itemBuyingPriceForPlayer(&hero, item.GetValue(), houseTable[house].fPriceMultiplier);
                ASSERT_GT(price, 0);
                ASSERT_LE(price, 10000);
                auto purchaseGold = tapes.gold();
                auto purchaseStock = tapes.custom([house] { return inspectedStock(house); });
                auto itemCount = tapes.custom([&hero] { return hero.inventory.size(); });
                const int beforeCount = hero.inventory.size();
                const auto beforeStock = inspectedStock(house);
                test.startTaping();
                game.tick();
                game.pressAndReleaseButton(BUTTON_LEFT, point);
                game.tick();
                test.stopTaping();
                EXPECT_EQ(purchaseGold, tape(10000, 10000 - price));
                EXPECT_EQ(itemCount, tape(beforeCount, beforeCount + 1));
                ASSERT_EQ(purchaseStock.size(), 2u);
                EXPECT_EQ(purchaseStock.front(), beforeStock);
                for (size_t record = 0; record < beforeStock.size(); ++record)
                    if (record != static_cast<size_t>(slot))
                        EXPECT_EQ(purchaseStock.back()[record], beforeStock[record]);
                EXPECT_EQ(pParty->standartItemsInShops[house][slot].itemId, ITEM_NULL);
                EXPECT_TRUE(static_cast<bool>(hero.inventory.find(item.itemId)));
            }
            const size_t firstSpeechFrame = sounds.size();
            auto exitOwners = tapes.custom(inspectionOwners);
            auto exitGold = tapes.gold();
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(leaveHouse(game, visit % 2 ? HOUSE_EXIT_INPUT_BUTTON : HOUSE_EXIT_INPUT_ESCAPE));
            test.stopTaping();
            std::vector<SoundId> farewell;
            for (size_t frame = firstSpeechFrame; frame < sounds.size(); ++frame)
                for (SoundId id : sounds[frame])
                    if (std::to_underlying(id) > baseSound && std::to_underlying(id) < baseSound + 100)
                        farewell.push_back(id);
            if (!alchemy && (visit == 1 || visit == 2)) {
                EXPECT_EQ(farewell, tape(static_cast<SoundId>(baseSound + (visit == 2 ? 4 : 3))));
            } else {
                EXPECT_TRUE(farewell.empty());
            }
            EXPECT_EQ(exitOwners, tape(exitOwners.front()));
            EXPECT_EQ(exitGold, tape(exitGold.front()));
        }
    }
}

static std::vector<std::string> refillRetainedOwners(const MM8PartyRecord &backing) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<std::string> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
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
        // Live portrait/talk animation is deliberately excluded from this retained-body comparison.
        std::string value = fmt::format("{}:{}:{}:{}:{}:", binding.instanceId, binding.definitionId,
            binding.definitionVersion, binding.rosterIndex, pParty->pCharacters.mm8FirstHirePaid(roster));
        value.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        result.push_back(std::move(value));
    }
    return result;
}

static void checkRecruitTimedRefill(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), 2u);
    ASSERT_TRUE(pNPCStats->pNPCData[clericNpc].Hired());
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    ASSERT_GT(pOutdoor->ddm.lastRespawnDay, 0);
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] { engine->config->debug.NoDamage.setValue(noDamage); });
    engine->config->debug.NoDamage.setValue(true); // Explicit protection during original-door placement and refill.
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.goToGame();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    for (const auto &member : pParty->pCharacters)
        ASSERT_EQ(member.timeToRecovery, 0_ticks);
    auto &cleric = pParty->pCharacters.rosterAt(2);
    ASSERT_GT(cleric.inventory.size(), 0);
    // Declared nonneutral retained-state canaries, applied only after the original Cleric hire has completed.
    cleric.health = 17;
    cleric.mana = 11;
    cleric.experience += 1234;
    cleric.uSkillPoints += 3;
    cleric.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    auto marked = *cleric.inventory.entries().begin();
    ASSERT_TRUE(marked->mm8RawRecord);
    marked->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD3);
    auto original = [&] {
        if (const auto packet = retainMM8SessionPacket(*pParty))
            return MM8PartyRecord(packet->read("party.bin"));
        return retainMM8NewSessionBacking(*pParty);
    }();
    auto owners = tapes.custom([original] { return refillRetainedOwners(original); });
    auto order = tapes.custom([] {
        std::vector<size_t> result;
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            result.push_back(pParty->pCharacters.rosterIdAt(slot));
        return result;
    });
    auto receipts = tapes.custom([] {
        std::vector<uint32_t> result = {pNPCStats->pNPCData[clericNpc].Hired(), pNPCStats->pNPCData[clericNpc].dialogue_3_evt_id};
        for (int roster = 0; roster < 50; ++roster)
            result.push_back(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
        return result;
    });
    auto held = tapes.custom([] { return itemBytes(pParty->pPickedItem); });
    auto maps = tapes.map();
    auto generation = tapes.custom([island] { return engine->_currentLoadedMapId == island ? pOutdoor->ddm.respawnCount : -1; });
    auto gold = tapes.gold();
    auto clock = tapes.time();
    const int before = pOutdoor->ddm.respawnCount;
    const int last = pOutdoor->ddm.lastRespawnDay;
    test.startTaping();
    game.tick();
    const auto expectedOwners = owners.front();
    const auto expectedReceipts = receipts.front();
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple));
    {
        // Declared zero-day refill interval on return, matching the existing storage-profile fixture.
        ScopedRollback interval(&pMapTable->pInfos[island].respawnIntervalDays, 0u);
        ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, island));
    }
    EXPECT_EQ(pOutdoor->ddm.respawnCount, before + 1);
    EXPECT_GE(pOutdoor->ddm.lastRespawnDay, last);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", clericHouse));
    EXPECT_FALSE(std::ranges::any_of(houseNpcs, [](const HouseNpcDesc &desc) { return desc.npc == &pNPCStats->pNPCData[clericNpc]; }));
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game, HOUSE_EXIT_INPUT_ESCAPE));
    test.stopTaping();
    EXPECT_EQ(owners, tape(expectedOwners));
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 2}));
    EXPECT_EQ(receipts, tape(expectedReceipts));
    EXPECT_EQ(held, tape(held.front()));
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(maps, tape(island, temple, island));
    EXPECT_EQ(generation, tape(before, -1, before + 1));
    EXPECT_TRUE(std::is_sorted(clock.begin(), clock.end()));
    EXPECT_LT(clock.back() - clock.front(), Duration::fromMinutes(1));
    testing::Test::RecordProperty("timed_native_recruit_refills", 1);
    testing::Test::RecordProperty("canonical_retained_refill_owners", 50);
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
    const auto remaining = findGreetingResident({deliveryNpc, clericNpc, resident.npc});
    ASSERT_NE(remaining.house, HOUSE_INVALID);
    pNPCStats->pNPCData[remaining.npc].house = clericHouse; // Declared co-resident placement, retaining its original identity and program.
    auto refreshMovie = tapes.custom([] { return pMovie_Track != nullptr; });
    auto remainingGreeting = tapes.custom([npc = remaining.npc] { return greetedState(pNPCStats->pNPCData[npc]); });
    auto residualOffer = tapes.custom([npc = remaining.npc] {
        return std::ranges::any_of(houseNpcs, [npc](const HouseNpcDesc &desc) { return desc.npc == &pNPCStats->pNPCData[npc]; });
    });
    auto refreshRoom = tapes.custom([] {
        return window_SpeakInHouse && window_SpeakInHouse->houseId() == clericHouse ? uCurrentHouse_Animation : -1;
    });
    NPCData &cleric = pNPCStats->pNPCData[clericNpc];
    auto refreshAtHire = tapes.custom([&cleric, npc = remaining.npc] {
        return std::pair(cleric.Hired(), greetedState(pNPCStats->pNPCData[npc]));
    });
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
    EXPECT_EQ(remainingGreeting, tape(std::string("none"), std::string("first"), std::string("second")));
    EXPECT_EQ(refreshAtHire, tape(std::pair(false, std::string("none")), std::pair(false, std::string("first")),
                                 std::pair(true, std::string("second"))));
    EXPECT_EQ(residualOffer, tape(false, true, false, true, false, true, false));
    const int clericAnimation = houseTable[clericHouse].uAnimationID;
    EXPECT_EQ(refreshRoom, tape(-1, clericAnimation, -1, clericAnimation, -1, clericAnimation, -1));
    EXPECT_EQ(refreshMovie, tape(false, true, false, true, false, true, false, true, false));
    EXPECT_EQ(partySize, tape(1, 2));
    EXPECT_EQ(roster, tape(std::vector<int>{0}, std::vector<int>{0, 2}));
    EXPECT_EQ(hired, tape(false, true));
    EXPECT_EQ(registered, tape(false, true));
    EXPECT_EQ(offered, tape(false, true, false));
    EXPECT_EQ(visits, tape(HOUSE_INVALID, deliveryHouse, HOUSE_INVALID, clericHouse, HOUSE_INVALID, clericHouse,
                           HOUSE_INVALID, clericHouse, HOUSE_INVALID));
    ASSERT_NO_FATAL_FAILURE(checkExitFlip(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(checkShopVisitSpeech(game, test, tapes, sounds));
    ASSERT_NO_FATAL_FAILURE(checkRecruitTimedRefill(game, test, tapes));
    testing::Test::RecordProperty("shop_farewell_visits", 8);
    testing::Test::RecordProperty("exit_flip_contexts", 2);
    testing::Test::RecordProperty("nonempty_recruit_refresh", 1);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("proprietor_visits", 2);
    testing::Test::RecordProperty("resident_visits", 3);
    testing::Test::RecordProperty("recruit_house_reentries", 2);
}
