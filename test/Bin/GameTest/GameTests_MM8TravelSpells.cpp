#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Timer.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);

// Independent native rows at 0x4FEA98, quest-bit code at 0x431BD2/0x431BBA, icon tables at 0x503B48/0x503B54.
static const mm8::TownPortalTown nativeRavenshore = {{10296, -12283, 1}, 0, 0, 2, 180, {274, 174}};
static const mm8::TownPortalTown nativeDaggerWound = {{7924, 5335, 737}, 897, 0, 1, 185, {460, 303}};

static void expectNativeTown(const mm8::TownPortalTown &actual, const mm8::TownPortalTown &expected) {
    EXPECT_EQ(actual.pos, expected.pos);
    EXPECT_EQ(actual.yaw, expected.yaw);
    EXPECT_EQ(actual.pitch, expected.pitch);
    EXPECT_EQ(actual.map, expected.map);
    EXPECT_EQ(actual.questBit, expected.questBit);
    EXPECT_EQ(actual.iconPos, expected.iconPos);
}

static void createWaterCaster(EngineController &game, SpellId spell) {
    // Declares a native Necromancer-to-Lich caster; this is not a promotion-quest completion.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; i++) // The first map greets the party.
        game.tick();
    game.goToGame();
    game.runGameRoutine([] {
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        const auto source = mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster));
        ASSERT_EQ(source, (mm8::ClassFormIdentity{0, std::nullopt}));
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {1, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(promotion.commit());
    });
    Character &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.classType, CLASS_MM8_LICH);
    ASSERT_EQ(hero.maxSkillMastery(SKILL_WATER), MASTERY_GRANDMASTER);
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Grandmaster Town Portal never rolls.
    hero.setSpellKnown(spell, true);
    hero.mana = 100;
}

static TestTape<WindowType> windowTape(CommonTapeRecorder &tapes) {
    return tapes.custom([] { return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL; });
}

static void openTownPortalBook(EngineController &game) {
    game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
}

static void clickTown(EngineController &game, const mm8::TownPortalTown &town) {
    const Pointi click = town.iconPos + Pointi(10, 10); // Inside the smallest town icon.
    game.moveMouse(click);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, click);
    game.tick();
}

static TestTape<int> beaconCountTape(CommonTapeRecorder &tapes) {
    return tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(pParty->pCharacters[0].vBeacons, [](const auto &beacon) { return beacon.has_value(); }));
    });
}

GAME_TEST(MM8TravelSpells, LloydsBeaconFailsInTheArena) {
    // Lloyd's Beacon opened its book in MM8's Arena, where the original fails the cast and spends nothing.
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON);
    const MapId start = engine->_currentLoadedMapId;
    const MapId arena = pMapTable->GetMapInfo("d42.blv");
    ASSERT_EQ(std::to_underlying(arena), 53);
    // Native route 15 lands in d42 at (3840, 2880, 193), independently pinned by MM8TravelRules.OwnedExecutable.
    const std::array<std::pair<MapId, Vec3f>, 2> sites = {{{start, pParty->pos}, {arena, Vec3f(3840, 2880, 193)}}};
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto beaconsTape = beaconCountTape(tapes);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    for (const auto &[map, position] : sites) {
        game.teleportTo(map, position, 0);
        game.goToGame();
        game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
        game.tick(); // The cast takes effect.
        game.tick(); // A book that the cast opens appears on the next frame.
        game.goToGame();
    }

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_LLOYDS_BEACON, WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start, arena));
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_EQ(beaconsTape, tape(0));
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
}

GAME_TEST(MM8TravelSpells, TownPortalOffersOnlyTheNativeTownsWhoseFountainsWereDrunk) {
    // MM8's Town Portal book offered MM7's towns behind MM7's quest bits, so a town unlocked at its MM8 fountain
    // couldn't be picked.
    createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
    const MapId start = engine->_currentLoadedMapId;
    const mm8::TownPortalTown &ravenshore = nativeRavenshore;
    expectNativeTown(mm8::travelRules().townPortal[1], ravenshore);
    const MapId destination = pMapTable->GetMapInfo("out02.odm");
    ASSERT_EQ(std::to_underlying(destination), ravenshore.map);
    ASSERT_NE(destination, start);
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos.xy(); });
    auto yawTape = tapes.custom([] { return pParty->_viewYaw; });
    auto mpTape = charTapes.mp(0);
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    openTownPortalBook(game);
    clickTown(game, ravenshore);
    EXPECT_EQ(windows.back(), WINDOW_TOWN_PORTAL); // Its fountain is still undrunk.
    game.goToGame();
    pParty->_questBits.set(static_cast<QuestBit>(ravenshore.questBit)); // Its fountain.
    openTownPortalBook(game);
    clickTown(game, ravenshore);
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL,
                            WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start, destination));
    EXPECT_EQ(positionTape.back(), ravenshore.pos.toFloat().xy());
    EXPECT_EQ(yawTape.back(), ravenshore.yaw);
    EXPECT_EQ(mpTape, tape(100, 80));
    EXPECT_CONTAINS(statusTape, localization->format(LSTR_TOWN_PORTAL_TO_S, pMapTable->pInfos[destination].name));
}

GAME_TEST(MM8TravelSpells, TownPortalPlacesThePartyAtTheTownOnItsOwnMap) {
    // MM8's Town Portal book had no native town on the party's own map, so the Dagger Wound town couldn't be picked
    // from Dagger Wound.
    createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
    const mm8::TownPortalTown &daggerWound = nativeDaggerWound;
    expectNativeTown(mm8::travelRules().townPortal[5], daggerWound);
    const MapId start = engine->_currentLoadedMapId;
    ASSERT_EQ(static_cast<MapId>(daggerWound.map), start);
    pParty->_questBits.set(static_cast<QuestBit>(daggerWound.questBit)); // Its fountain.
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos.xy(); });
    auto yawTape = tapes.custom([] { return pParty->_viewYaw; });
    auto mpTape = charTapes.mp(0);
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    openTownPortalBook(game);
    clickTown(game, daggerWound);

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start));
    EXPECT_EQ(positionTape.back(), daggerWound.pos.toFloat().xy());
    EXPECT_EQ(yawTape.back(), daggerWound.yaw);
    EXPECT_EQ(mpTape, tape(100, 80));
}

GAME_TEST(MM8TravelSpells, LloydsBeaconBookAnswersAtItsNativeTabsAndSlots) {
    // MM8's Lloyd's Beacon book kept MM7's tab and slot hit boxes, so clicks on the native book's tabs and slots missed.
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON);
    const Pointi setTab = {493, 49}; // Inside the native Set Beacon tab at (483, 39).
    const Pointi recallTab = {493, 101}; // Inside the native Recall Beacon tab at (483, 91).
    const Pointi centerSlot = {266, 239}; // Middle of native slot 2 at (220, 205).
    auto windows = windowTape(tapes);
    auto beaconTape = charTapes.hasBeacon(0, 2);
    auto beaconsTape = beaconCountTape(tapes);
    auto mpTape = charTapes.mp(0);
    auto titlesTape = tapes.titleLines();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, recallTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, centerSlot); // An empty slot recalls nothing.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, setTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, centerSlot);
    game.tick();
    game.tick(); // The book closes on the frame after the beacon is set.

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_LLOYDS_BEACON, WINDOW_NULL));
    EXPECT_EQ(beaconTape, tape(false, true));
    EXPECT_EQ(beaconsTape, tape(0, 1));
    EXPECT_EQ(mpTape, tape(100, 70));
    const auto titles = titlesTape.flatten();
    for (LstrId title : {LSTR_SET_BEACON, LSTR_RECALL_BEACON})
        EXPECT_TRUE(std::ranges::any_of(titles, [&](const DrawnLine &line) { return line.text == localization->str(title); })) << localization->str(title);
    const auto quads = quadsTape.flatten();
    EXPECT_TRUE(std::ranges::any_of(quads, [](const DrawnQuad &quad) { return quad.texture == "irbgrnd" && quad.position == Pointi(0, 0); }));
}

// Native MM8 slot table0x503B60; positions are independent of the live button rectangles.
static constexpr std::array<Pointi, 5> nativeBeaconCenters = {{{156, 134}, {376, 134}, {266, 239}, {156, 364}, {376, 364}}};
using BeaconCapture = std::function<void(std::string_view)>;

static void expectLloydBook() {
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
}

static void openLearnedLloyd(EngineController &game, int caster = 0) {
    game.castSpell(caster, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(expectLloydBook());
}

struct BeaconOwnerProbe {
    bool present = false;
    Time expiry;
    Vec3f position = {};
    int yaw = 0;
    int pitch = 0;
    uint16_t opaque = 0;
    MapId map = MAP_INVALID;
    const GraphicsImage *image = nullptr;
    std::array<std::byte, 28> backing = {};
    bool operator==(const BeaconOwnerProbe &) const = default;
};

static std::array<BeaconOwnerProbe, 250> beaconOwnerProbe() {
    std::array<BeaconOwnerProbe, 250> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        const Character &body = pParty->pCharacters.rosterAt(roster);
        for (size_t slot = 0; slot < 5; ++slot) {
            auto &probe = result[5 * roster + slot];
            probe.backing = body.mm8BeaconBacking[slot];
            if (const auto &beacon = body.vBeacons[slot])
                probe = {true, beacon->uBeaconTime, beacon->_partyPos, beacon->_partyViewYaw, beacon->_partyViewPitch,
                         beacon->unknown, beacon->mapId, beacon->image.get(), body.mm8BeaconBacking[slot]};
        }
    }
    return result;
}

static void checkNativeBeaconExpiry(EngineController &game, const BeaconCapture &capture = {}) {
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
    Character &hero = pParty->pCharacters[0];
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    // The real spellbook confirmation queued this cast. Pause its entry before the constructor runs: no clock writes
    // or guessed future frame offsets. This proves the exact boundary, not natural elapsed time while a book is open.
    Time entryTime;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        entryTime = pParty->GetPlayingTime();
        for (int slot = 0; slot < 5; ++slot) {
            ASSERT_TRUE(hero.setBeacon(slot, Duration::fromDays(1)));
            hero.vBeacons[slot]->uBeaconTime = slot == 0 ? entryTime : entryTime - 1_ticks;
            hero.vBeacons[slot]->unknown = 0x4100 + slot;
            hero.mm8BeaconBacking[slot].fill(std::byte{0xA5}); // Full28-byte clear canary, not a native map fixture.
        }
    });
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(expectLloydBook());
    ASSERT_EQ(pParty->GetPlayingTime(), entryTime);
    ASSERT_TRUE(hero.vBeacons[0]);
    EXPECT_EQ(hero.vBeacons[0]->uBeaconTime, entryTime);
    EXPECT_EQ(hero.vBeacons[0]->unknown, 0x4100);
    EXPECT_EQ(hero.mm8BeaconBacking[0][27], std::byte{0xA5});
    const std::array<std::byte, 28> zero = {};
    for (int slot = 1; slot < 5; ++slot) {
        EXPECT_FALSE(hero.vBeacons[slot]);
        EXPECT_EQ(hero.mm8BeaconBacking[slot], zero);
    }
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101));
    game.tick(2);
    if (capture) capture("lloyd-expiry-equality");
    game.pressGuiButton("LloydsBook_Close");
    game.tick(2);
    ASSERT_GT(pParty->GetPlayingTime(), entryTime);
    ASSERT_TRUE(hero.vBeacons[0]); // Ordinary clock passage does not purge until the book opens again.
    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
    for (int slot = 0; slot < 5; ++slot) {
        EXPECT_FALSE(hero.vBeacons[slot]);
        EXPECT_EQ(hero.mm8BeaconBacking[slot], zero);
    }
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101));
    game.tick(2);
    if (capture) capture("lloyd-expiry-cleared");
    const int mana = hero.mana;
    const Duration recovery = hero.timeToRecovery;
    const Vec3f position = pParty->pos;
    const int yaw = pParty->_viewYaw;
    const int pitch = pParty->_viewPitch;
    game.pressAndReleaseButton(BUTTON_LEFT, nativeBeaconCenters[0]);
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(expectLloydBook());
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(hero.timeToRecovery, recovery);
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(pParty->_viewYaw, yaw);
    EXPECT_EQ(pParty->_viewPitch, pitch);
    game.pressGuiButton("LloydsBook_Close");
    game.tick(2);
    // Independent ordinary-time witness: a short future beacon survives until real ticks pass its deadline.
    game.runGameRoutine([&] { ASSERT_TRUE(hero.setBeacon(4, Duration::fromDays(1))); });
    const Time futureDeadline = pParty->GetPlayingTime() + 64_ticks;
    hero.vBeacons[4]->uBeaconTime = futureDeadline;
    for (int frame = 0; frame < 64 && pParty->GetPlayingTime() <= futureDeadline; ++frame)
        game.tick();
    ASSERT_GT(pParty->GetPlayingTime(), futureDeadline);
    ASSERT_TRUE(hero.vBeacons[4]);
    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
    EXPECT_FALSE(hero.vBeacons[4]);
    EXPECT_EQ(hero.mm8BeaconBacking[4], zero);
    game.pressGuiButton("LloydsBook_Close");
    game.tick(2);
}

static void checkNativeBeaconRetainedOwner(EngineController &game, const BeaconCapture &capture = {}) {
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
    const Character prototype = pParty->pCharacters[0];
    for (size_t roster : {size_t{7}, size_t{49}})
        pParty->pCharacters.rosterAt(roster) = prototype; // Declared bodies; stable retained identities stay with the owner.
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 3>{0, 7, 49});
    pParty->setActiveCharacterIndex(2);
    GameUI_LoadPlayerPortraitsAndVoices();
    game.runGameRoutine([] { ASSERT_TRUE(pParty->pCharacters.rosterAt(0).setBeacon(4, Duration::fromDays(100))); });
    pParty->pCharacters.rosterAt(0).vBeacons[4]->_partyPos.x += 128;
    pParty->pCharacters.rosterAt(49).cleanupMM8Beacons(pParty->GetPlayingTime()); // Explicit empty-owner baseline.
    const auto before = beaconOwnerProbe();
    ASSERT_FALSE(pParty->pCharacters.rosterAt(49).vBeacons[4]);
    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game, 2));
    const Time installedAt = pParty->GetPlayingTime();
    const Vec3f installedPosition = pParty->pos;
    const int installedYaw = pParty->_viewYaw;
    const int installedPitch = pParty->_viewPitch;
    const MapId installedMap = engine->_currentLoadedMapId;
    const int manaBefore = pParty->pCharacters.rosterAt(49).mana;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 49));
    game.tick(2);
    game.pressAndReleaseButton(BUTTON_LEFT, nativeBeaconCenters[4]);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    const auto after = beaconOwnerProbe();
    for (size_t owner = 0; owner < after.size(); ++owner)
        if (owner != 49 * 5 + 4)
            EXPECT_EQ(after[owner], before[owner]) << owner;
    const Character &caster = pParty->pCharacters.rosterAt(49);
    ASSERT_TRUE(caster.vBeacons[4]);
    const LloydBeacon stored = *caster.vBeacons[4];
    EXPECT_EQ(stored.uBeaconTime, installedAt + Duration::fromDays(70));
    EXPECT_EQ(stored._partyPos, installedPosition);
    EXPECT_EQ(stored._partyViewYaw, installedYaw);
    EXPECT_EQ(stored._partyViewPitch, installedPitch);
    EXPECT_EQ(stored.mapId, installedMap);
    ASSERT_TRUE(stored.image);
    EXPECT_EQ(stored.image->size(), Sizei(92, 68));
    EXPECT_EQ(caster.mana, manaBefore - 30);
    EXPECT_GT(caster.timeToRecovery, 0_ticks);
    EXPECT_EQ(pSpellDatas[SPELL_WATER_LLOYDS_BEACON].recovery_per_skill[MASTERY_GRANDMASTER], 250_ticks);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{49, 7});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 49u);
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(20);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    ASSERT_GT((pParty->pos - installedPosition).xy().length(), 10);
    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101));
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters[0].vBeacons[4]->image, stored.image);
    if (capture) capture("lloyd-retained-owner");
    const auto beforeRecall = beaconOwnerProbe();
    const int recallMana = pParty->pCharacters[0].mana;
    game.pressAndReleaseButton(BUTTON_LEFT, nativeBeaconCenters[4]);
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->pos.xy(), installedPosition.xy());
    EXPECT_EQ(pParty->_viewYaw, installedYaw);
    EXPECT_EQ(pParty->_viewPitch, installedPitch);
    EXPECT_EQ(pParty->pCharacters[0].mana, recallMana - 30);
    EXPECT_EQ(beaconOwnerProbe(), beforeRecall);
}

GAME_TEST(MM8TravelSpells, LloydBookPurgesExpiredOwnersAtTheNativeBoundary) {
    ASSERT_NO_FATAL_FAILURE(checkNativeBeaconExpiry(game));
}

GAME_TEST(MM8TravelSpells, LloydBookKeepsItsRetainedOwnerAcrossPartyCompaction) {
    ASSERT_NO_FATAL_FAILURE(checkNativeBeaconRetainedOwner(game));
}

GAME_TEST(MM8TravelSpells, DISABLED_CaptureNativeTravel) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TRAVEL_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](std::string_view name, bool preserveScreen = true) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        test.stopTaping(); // Explicit offscreen redraw must not accumulate in the next input frame's tapes.
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, preserveScreen));
        test.startTaping();
    };
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON); // Existing explicit GM Water/spell/mana fixture.
    Character &hero = pParty->pCharacters[0];
    auto titlesTape = tapes.titleLines();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    game.tick();
    const auto expectLloydTitle = [&](bool recalling) {
        const auto &lines = titlesTape.back();
        EXPECT_TRUE(std::ranges::any_of(lines, [&](const DrawnLine &line) {
            return line.text == localization->str(recalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON);
        }));
        EXPECT_EQ(std::ranges::count_if(lines, [](const DrawnLine &line) {
            return line.text == localization->str(LSTR_AVAILABLE);
        }), recalling ? 0 : 5);
    };
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 49)); // Select Set through its native tab before labelling the frame.
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    expectLloydTitle(false);
    capture("lloyd-set-empty");
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101)); // Native Recall tab.
    game.tick();
    expectLloydTitle(true);
    capture("lloyd-recall-empty");
    const int manaBeforeEmptyRecall = hero.mana;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(266, 239)); // Empty native slot 2 recalls nothing.
    game.tick();
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    EXPECT_EQ(hero.mana, manaBeforeEmptyRecall);
    EXPECT_EQ(std::ranges::count_if(hero.vBeacons, [](const auto &value) { return value.has_value(); }), 0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 49)); // Native Set tab.
    game.tick();
    const int manaBeforeSet = hero.mana;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(266, 239));
    game.tick(2);
    ASSERT_TRUE(hero.vBeacons[2].has_value());
    EXPECT_EQ(hero.mana, manaBeforeSet - 30);
    for (int frame = 0; frame < 600 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101));
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    expectLloydTitle(true);
    EXPECT_TRUE(std::ranges::any_of(titlesTape.back(), [&](const DrawnLine &line) {
        return line.text == pMapTable->pInfos[engine->_currentLoadedMapId].name;
    }));
    capture("lloyd-recall-stored");
    game.goToGame();
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL, true); // The same explicit spell fixture as the regular provider tests.
    // Independent owned-MM8-Rel.exe oracle: rows 0x4FEA98, icons 0x503B48/0x503B54,
    // and quest-bit immediates 0x431BBA..0x431BD8. These are not copied from the live UI state.
    const std::array<Vec3i, 6> nativePositions = {{{-8, 15447, 448}, {10296, -12283, 1}, {-1632, -1630, -2239},
                                                {2579, -1597, 384}, {-7088, -15860, 97}, {7924, 5335, 737}}};
    constexpr std::array<int, 6> nativeYaws = {512, 0, 776, 512, 0, 897};
    constexpr std::array<int, 6> nativeMaps = {3, 2, 35, 13, 6, 1};
    constexpr std::array<int, 6> nativeQuestBits = {181, 180, 184, 183, 182, 185};
    const std::array<Pointi, 6> nativeIcons = {{{269, 36}, {274, 174}, {14, 298}, {204, 348}, {444, 127}, {460, 303}}};
    constexpr std::array<std::string_view, 6> nativeTextures = {"tpharmndy", "tpelf", "tpwarlock", "tpisland", "tpheaven", "tphell"};
    ASSERT_EQ(mm8::travelRules().townPortal.size(), nativeMaps.size());
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        SCOPED_TRACE(i);
        const auto &row = mm8::travelRules().townPortal[i];
        EXPECT_EQ(row.pos, nativePositions[i]);
        EXPECT_EQ(row.yaw, nativeYaws[i]);
        EXPECT_EQ(row.pitch, 0);
        EXPECT_EQ(row.map, nativeMaps[i]);
        EXPECT_EQ(row.questBit, nativeQuestBits[i]);
        EXPECT_EQ(row.iconPos, nativeIcons[i]);
    }
    const auto &town = mm8::travelRules().townPortal[1];
    const MapId destination = pMapTable->GetMapInfo("out02.odm"); // Native row 1: Ravenshore.
    ASSERT_EQ(std::to_underlying(destination), 2);
    ASSERT_FALSE(pParty->_questBits.test(static_cast<QuestBit>(nativeQuestBits[1])));
    const int manaBeforePortal = hero.mana;
    openTownPortalBook(game);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        const auto marker = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("TownPortalBook_Marker{}", i), &GUIButton::id);
        EXPECT_EQ(marker != pGUIWindow_CurrentMenu->vButtons.end(), pParty->_questBits.test(static_cast<QuestBit>(nativeQuestBits[i])));
    }
    capture("town-portal-locked");
    clickTown(game, town);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    EXPECT_EQ(hero.mana, manaBeforePortal);
    game.goToGame();
    for (int bit : nativeQuestBits)
        pParty->_questBits.set(static_cast<QuestBit>(bit)); // Explicit six-fountain permissions, not walked acquisition.
    openTownPortalBook(game);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        SCOPED_TRACE(i);
        const auto marker = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("TownPortalBook_Marker{}", i), &GUIButton::id);
        ASSERT_NE(marker, pGUIWindow_CurrentMenu->vButtons.end());
        EXPECT_EQ((*marker)->rect.topLeft(), nativeIcons[i]);
        EXPECT_EQ((*marker)->msg_param, i);
        game.moveMouse(nativeIcons[i] + Pointi(10, 10));
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(quadsTape.back(), [&](const DrawnQuad &quad) {
            return quad.texture == nativeTextures[i] && quad.position == nativeIcons[i];
        }));
    }
    game.moveMouse(nativeIcons[1] + Pointi(10, 10));
    game.tick();
    capture("town-portal-unlocked");
    clickTown(game, town);
    game.skipLoadingScreen();
    game.tick();
    EXPECT_EQ(engine->_currentLoadedMapId, destination);
    EXPECT_EQ(pParty->pos.xy(), Vec3f(10296, -12283, 1).xy());
    EXPECT_EQ(pParty->_viewYaw, 0);
    EXPECT_EQ(pParty->_viewPitch, 0);
    EXPECT_EQ(pParty->pCharacters[0].mana, manaBeforePortal - 20);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    capture("town-portal-arrival", false);
    game.goToMainMenu();
    ASSERT_NO_FATAL_FAILURE(checkNativeBeaconExpiry(game, [&](std::string_view name) { capture(name); }));
    ASSERT_NO_FATAL_FAILURE(checkNativeBeaconRetainedOwner(game, [&](std::string_view name) { capture(name); }));
}
