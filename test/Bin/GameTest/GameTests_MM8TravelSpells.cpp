#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <filesystem>
#include <system_error>
#include <map>
#include <memory>
#include <vector>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/Timer.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/MM8BeaconResources.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/SaveLoad.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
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


namespace native_travel_test {
using Files = std::map<std::string, std::optional<std::string>>;

static Files files(bool primaryOnly = false) {
    Files result;
    for (const char *name : {"save000.mm8", "save000.mm8.bak", "autosave.mm8", "autosave.mm8.bak",
                            "quicksave0.mm8", "quicksave0.mm8.bak"}) {
        if (primaryOnly && !std::string_view(name).starts_with("save000."))
            continue;
        const auto path = fmt::format("saves/{}", name);
        result[path] = ufs->exists(path) ? std::optional<std::string>(ufs->read(path).str()) : std::nullopt;
    }
    return result;
}

static void unchanged(const Files &before) {
    for (const auto &[path, bytes] : before) {
        EXPECT_EQ(ufs->exists(path), bytes.has_value()) << path;
        if (bytes)
            EXPECT_EQ(ufs->read(path).str(), *bytes) << path;
    }
}

static void expectSlots(int count) {
    ASSERT_NO_FATAL_FAILURE(expectLloydBook());
    for (int slot = 0; slot < 5; ++slot) {
        const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("LloydsBook_Slot{}", slot), &GUIButton::id);
        EXPECT_EQ(button != pGUIWindow_CurrentMenu->vButtons.end(), slot < count) << slot;
    }
}

static MM8ItemRecord holdLloyd(EngineController &game) {
    MM8ItemRecord result;
    game.runGameRoutine([&] {
        ASSERT_EQ(mm8::spellForScroll(static_cast<ItemId>(332)), SPELL_WATER_LLOYDS_BEACON);
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(332)); // Declared native scroll acquisition fixture.
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0x6D);
        pParty->setHoldingItem(scroll);
        result = ore_test::nativeItem(pParty->pPickedItem);
    });
    return result;
}

static void useHeld(EngineController &game) {
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick(3); // Real portrait input queues the held scroll, then opens its native book.
}

static void openHeldLloyd(EngineController &game, int slots) {
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(332));
    ASSERT_NO_FATAL_FAILURE(useHeld(game));
    ASSERT_NO_FATAL_FAILURE(expectSlots(slots));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // Accepted ordinary scroll queue, not an extra book charge.
}

static void closeLloyd(EngineController &game) {
    game.pressGuiButton("LloydsBook_Close");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void retainConsciousCompanionForRefusal() {
    // Declared occupancy and condition fixture: incapacitating the sole protagonist would trigger real party defeat.
    auto &companion = pParty->pCharacters.rosterAt(7);
    companion.conditions.resetAll();
    companion.health = companion.GetMaxHealth();
    companion.timeToRecovery = 0_ticks;
    ASSERT_TRUE(companion.CanAct());
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 7});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
}

static void settle(EngineController &game) {
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

static void expectBeacons(const Party &actual, const Party &expected) {
    ASSERT_EQ(actual.pCharacters.rosterSize(), expected.pCharacters.rosterSize());
    for (size_t roster = 0; roster < actual.pCharacters.rosterSize(); ++roster)
        for (size_t slot = 0; slot < 5; ++slot) {
            const auto &a = actual.pCharacters.rosterAt(roster).vBeacons[slot];
            const auto &e = expected.pCharacters.rosterAt(roster).vBeacons[slot];
            ASSERT_EQ(a.has_value(), e.has_value()) << roster << ':' << slot;
            if (!e)
                continue;
            EXPECT_EQ(a->uBeaconTime, e->uBeaconTime);
            EXPECT_EQ(a->_partyPos, e->_partyPos);
            EXPECT_EQ(a->_partyViewYaw, e->_partyViewYaw);
            EXPECT_EQ(a->_partyViewPitch, e->_partyViewPitch);
            EXPECT_EQ(a->unknown, e->unknown);
            EXPECT_EQ(a->mapId, e->mapId);
            ASSERT_TRUE(a->image);
            EXPECT_EQ(a->image->size(), Sizei(92, 68));
        }
}

static void load(EngineController &game, std::string_view name, const MM8StagedSession &expected) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, name, expected));
    ASSERT_NO_FATAL_FAILURE(expectBeacons(*pParty, expected.party()));
}

static void sameMapPortal(EngineController &game, const mm8::TownPortalTown &town) {
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(town.map));
    const auto before = files();
    const auto beacons = beaconOwnerProbe();
    const auto mana = pParty->pCharacters[0].mana;
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    ASSERT_NO_FATAL_FAILURE(clickTown(game, town));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(town.map));
    EXPECT_EQ(pParty->pos.xy(), town.pos.toFloat().xy());
    EXPECT_EQ(pParty->_viewYaw, town.yaw);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20); // Existing native learned-GM payment, not scroll policy.
    EXPECT_EQ(beaconOwnerProbe(), beacons);
    ASSERT_NO_FATAL_FAILURE(unchanged(before)); // In particular, no creation/replacement/backup of an autosave.
    ASSERT_NO_FATAL_FAILURE(settle(game));
}
} // namespace native_travel_test

GAME_TEST(MM8TravelSpells, HeldLloydSlotsReadLearnedWaterWhileSourceDurationAndCancelRefusalStayIndependent) {
    constexpr std::array<Mastery, 5> mastery = {MASTERY_NONE, MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER};
    constexpr std::array<int, 5> slots = {1, 1, 3, 5, 5}; // Independent native book0x4D4296, not scroll Master5slots.
    for (size_t row = 0; row < mastery.size(); ++row) {
        SCOPED_TRACE(row);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
        engine->config->debug.AllMagic.setValue(false);
        engine->config->debug.NoDamage.setValue(true);
        auto &hero = pParty->pCharacters[0];
        hero.setSkillValue(SKILL_WATER, mastery[row] == MASTERY_NONE ? CombinedSkillValue::none() : CombinedSkillValue(10, mastery[row]));
        ASSERT_NO_FATAL_FAILURE(native_travel_test::retainConsciousCompanionForRefusal());
        const auto before = beaconOwnerProbe();
        const auto items = ore_test::ownedItems(*pParty);
        const int mana = hero.mana;
        const auto scroll = native_travel_test::holdLloyd(game);
        hero.health = 0;
        hero.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime()); // Explicit refusal fixture.
        ASSERT_NO_FATAL_FAILURE(native_travel_test::useHeld(game));
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), scroll);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(beaconOwnerProbe(), before);
        hero.conditions.reset(CONDITION_UNCONSCIOUS);
        hero.health = hero.GetMaxHealth();
        ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, slots[row]));
        game.pressGuiButton("LloydsBook_RecallTab");
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, nativeBeaconCenters[0]); // Empty Recall has no result or second cost.
        game.tick();
        ASSERT_NO_FATAL_FAILURE(expectLloydBook());
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(beaconOwnerProbe(), before);
        ASSERT_NO_FATAL_FAILURE(native_travel_test::closeLloyd(game));
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(beaconOwnerProbe(), before); // Closing an accepted scroll book creates no beacon or refund duplicate.

        (void)native_travel_test::holdLloyd(game);
        ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, slots[row]));
        if (slots[row] < 5) {
            game.pressAndReleaseButton(BUTTON_LEFT, nativeBeaconCenters[slots[row]]); // No native button owns this slot.
            game.tick();
            ASSERT_NO_FATAL_FAILURE(expectLloydBook());
            EXPECT_EQ(beaconOwnerProbe(), before);
            EXPECT_EQ(hero.mana, mana);
            EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        }
        const Time installed = pParty->GetPlayingTime();
        game.pressGuiButton(fmt::format("LloydsBook_Slot{}", slots[row] - 1));
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_TRUE(hero.vBeacons[slots[row] - 1]);
        EXPECT_EQ(hero.vBeacons[slots[row] - 1]->uBeaconTime, installed + Duration::fromDays(35)); // Queued rank5 *7days.
        EXPECT_EQ(hero.mana, mana);
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_EQ(hero.getSkillValue(SKILL_WATER), mastery[row] == MASTERY_NONE ? CombinedSkillValue::none() : CombinedSkillValue(10, mastery[row]));
    }
}

GAME_TEST(MM8TravelSpellProfile, DISABLED_WriteProfile) {
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true); // Deferred recovery departure-file control.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_EXPERT)); // Declared learned-slot fixture.
    (void)native_travel_test::holdLloyd(game);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, 3));
    const Time installed = pParty->GetPlayingTime();
    game.pressGuiButton("LloydsBook_Slot2");
    game.tick(2);
    ASSERT_TRUE(hero.vBeacons[2]);
    EXPECT_EQ(hero.vBeacons[2]->uBeaconTime, installed + Duration::fromDays(35));
    EXPECT_EQ(hero.mana, 100);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
    pParty->_questBits.set(static_cast<QuestBit>(180));
    pParty->_questBits.set(static_cast<QuestBit>(185)); // Explicit native fountain permissions, not walked acquisition.
    const auto departure = pParty->pos;
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore));
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(2));
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8"));
    const auto autosave = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(autosave->header().mapName(), "out01.odm");
    EXPECT_EQ(autosave->party().pos.xy(), departure.xy());
    EXPECT_EQ(autosave->party().pCharacters[0].mana, 100); // Preserve the existing pre-payment departure boundary.
    EXPECT_EQ(autosave->party().pCharacters[0].timeToRecovery, 0_ticks); // S29 defers the learned source's recovery past this save.
    EXPECT_EQ(hero.mana, 80);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_EXPERT));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    EXPECT_EQ(primary->header().mapName(), "out02.odm");
    EXPECT_EQ(primary->party().pCharacters[0].getSkillValue(SKILL_WATER), CombinedSkillValue(10, MASTERY_EXPERT));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(primary->party(), *pParty));
}

GAME_TEST(MM8TravelSpellProfile, DISABLED_ContinueProfile) {
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true);
    const auto primaryFiles = native_travel_test::files(true);
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto incomingAutosave = Blob::copy(ufs->read("saves/autosave.mm8"));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "save000.mm8", *primary));
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue(10, MASTERY_EXPERT));
    const auto beacons = beaconOwnerProbe();
    const auto mana = hero.mana;
    (void)native_travel_test::holdLloyd(game); // Separate declared scroll source after this fresh ordinary Load.
    ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, 3));
    game.pressGuiButton("LloydsBook_RecallTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot0"); // Saved slot2 remains; empty slot0 cannot recall or pay again.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectLloydBook());
    ASSERT_NO_FATAL_FAILURE(native_travel_test::closeLloyd(game));
    EXPECT_EQ(beaconOwnerProbe(), beacons);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(hero.timeToRecovery, 0_ticks);
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Declared learned cast prerequisite.
    ASSERT_NO_FATAL_FAILURE(native_travel_test::sameMapPortal(game, nativeRavenshore));
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), incomingAutosave.str());
    const auto departure = pParty->pos;
    const auto departureMana = hero.mana;
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound));
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(1));
    const auto autosave = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(autosave->header().mapName(), "out02.odm");
    EXPECT_EQ(autosave->party().pos.xy(), departure.xy());
    EXPECT_EQ(autosave->party().pCharacters[0].mana, departureMana);
    EXPECT_EQ(hero.mana, departureMana - 20);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(autosave->party(), primary->party()));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(quick->header().mapName(), "out01.odm");
    ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(quick->party(), primary->party()));
    const auto image = mm8NativeBeaconImageName(0, 2);
    EXPECT_EQ(quick->originalPacket().read(image).str(), primary->originalPacket().read(image).str());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(primaryFiles));
    ASSERT_TRUE(ufs->exists("saves/autosave.mm8.bak"));
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), incomingAutosave.str());
}

GAME_TEST(MM8TravelSpellProfile, DISABLED_VerifyRetainedProfile) {
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true);
    const auto files = native_travel_test::files();
    const auto primary = fortune_test::saved("save000.mm8");
    const auto departure = fortune_test::saved("autosave.mm8");
    const auto arrival = fortune_test::saved("quicksave0.mm8");
    ASSERT_EQ(primary->header().mapName(), "out02.odm");
    ASSERT_EQ(departure->header().mapName(), "out02.odm");
    ASSERT_EQ(arrival->header().mapName(), "out01.odm");
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "save000.mm8", *primary));
    ASSERT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_WATER), CombinedSkillValue(10, MASTERY_EXPERT));
    (void)native_travel_test::holdLloyd(game);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, 3));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::closeLloyd(game));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "autosave.mm8", *departure));
    EXPECT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(2));
    EXPECT_EQ(pParty->pCharacters[0].mana, departure->party().pCharacters[0].mana);
    EXPECT_EQ(pParty->pos.xy(), departure->party().pos.xy());
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "quicksave0.mm8", *arrival));
    EXPECT_EQ(pParty->pCharacters[0].mana, departure->party().pCharacters[0].mana - 20);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::sameMapPortal(game, nativeDaggerWound));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

namespace held_portal_test {
static void safeSite(EngineController &game) {
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Explicit safe casting site, not a naturally cleared map.
    game.tick();
    ASSERT_FALSE(pParty->GetRedOrYellowAlert());
}

static void prepare(EngineController &game, int mana) {
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_TOWN_PORTAL));
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(false); // Existing held-payment suite quotes native opening cost.
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.TownPortal.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue::none());
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL, false); // The source, not learned Water, admits this cast.
    hero.mana = mana;
    hero.timeToRecovery = 0_ticks;
}

static MM8ItemRecord hold(EngineController &game) {
    MM8ItemRecord result;
    game.runGameRoutine([&] {
        ASSERT_EQ(mm8::spellForScroll(static_cast<ItemId>(330)), SPELL_WATER_TOWN_PORTAL);
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(330)); // Declared native acquisition fixture.
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0x57);
        pParty->setHoldingItem(scroll);
        result = ore_test::nativeItem(pParty->pPickedItem);
    });
    return result;
}

static void attempt(EngineController &game, bool success) {
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(330));
    auto *random = application->component<EngineRandomComponent>();
    const auto previous = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    // Declared RNG acquisition fixture: queued rank 5/Master has a 50% roll. No cast result/book is forged.
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, success ? 0u : 60u});
    ASSERT_NO_FATAL_FAILURE(native_travel_test::useHeld(game));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    if (success) {
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        if (!pParty->bTurnBasedModeOn)
            EXPECT_EQ(pParty->pCharacters[0].timeToRecovery > 0_ticks, !engine->config->gameplay.FixMM8TownPortalRecovery.value());
        // In turn-based mode ApplyPlayerAction transfers recovery into queue initiative. The dedicated
        // turn-based control compares the actual settled turn/queue owner, rather than this realtime field.
    } else {
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    }
}

static void close(EngineController &game) {
    game.pressGuiButton("TownPortalBook_Close");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}
} // namespace held_portal_test

GAME_TEST(MM8TravelSpells, HeldTownPortalPaysTwentyOnlyWhenFundedAfterCommittingSameMapHop) {
    for (int mana : {100, 20, 19, 7, 0}) {
        SCOPED_TRACE(mana);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(held_portal_test::prepare(game, mana));
        pParty->_questBits.set(static_cast<QuestBit>(185)); // Declared native Dagger Wound fountain permission.
        const auto items = ore_test::ownedItems(*pParty);
        const auto files = native_travel_test::files();
        (void)held_portal_test::hold(game);
        auto sounds = tapes.sounds();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
        EXPECT_EQ(pParty->pCharacters[0].mana, mana); // Successful opening recovers but has no destination charge.
        ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound));
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(1));
        EXPECT_EQ(pParty->pos.xy(), nativeDaggerWound.pos.toFloat().xy());
        EXPECT_EQ(pParty->_viewYaw, nativeDaggerWound.yaw);
        EXPECT_EQ(pParty->pCharacters[0].mana, mana >= 20 ? mana - 20 : mana);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
        if (mana < 20)
            EXPECT_CONTAINS(sounds.flatten(), MM8_SOUND_SPELL_FAIL);
        ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files)); // Same-map destination never autosaves.
        ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
        EXPECT_EQ(pParty->pCharacters[0].mana, mana >= 20 ? mana - 20 : mana); // No later queued payment.
    }
}

GAME_TEST(MM8TravelSpells, HeldTownPortalRefusalFailedRollAndCloseKeepTheirDistinctSourceAndRecoveryCosts) {
    ASSERT_NO_FATAL_FAILURE(held_portal_test::prepare(game, 100));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::retainConsciousCompanionForRefusal());
    const auto items = ore_test::ownedItems(*pParty);
    const auto files = native_travel_test::files();
    const auto position = pParty->pos;
    const auto scroll = held_portal_test::hold(game);
    auto &hero = pParty->pCharacters[0];
    hero.health = 0;
    hero.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime()); // Actual held-input refusal fixture.
    ASSERT_NO_FATAL_FAILURE(native_travel_test::useHeld(game));
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), scroll);
    EXPECT_EQ(hero.mana, 100);
    EXPECT_EQ(hero.timeToRecovery, 0_ticks);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    hero.conditions.reset(CONDITION_UNCONSCIOUS);
    hero.health = hero.GetMaxHealth();
    auto sounds = tapes.sounds();
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, false));
    EXPECT_CONTAINS(sounds.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_EQ(hero.mana, 100);
    EXPECT_EQ(hero.timeToRecovery, 0_ticks);
    EXPECT_EQ(pParty->pos.xy(), position.xy());
    EXPECT_EQ(ore_test::ownedItems(*pParty), items); // Failed accepted source is consumed once, without a refund.
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));

    (void)held_portal_test::hold(game); // A second declared source, not a refunded failed scroll.
    ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
    const auto quotedRecovery = hero.timeToRecovery;
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore)); // Locked marker input cannot commit or pay.
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    EXPECT_EQ(hero.mana, 100);
    EXPECT_EQ(hero.timeToRecovery, quotedRecovery); // Book pauses time; no fresh recovery from invalid choice.
    ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
    EXPECT_EQ(hero.mana, 100);
    EXPECT_GT(hero.timeToRecovery, 0_ticks); // Native successful-open recovery remains after Close.
    EXPECT_LE(hero.timeToRecovery, quotedRecovery);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->pos.xy(), position.xy());
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
}

GAME_TEST(MM8HeldTownPortalProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(held_portal_test::prepare(game, 100));
    pParty->_questBits.set(static_cast<QuestBit>(180));
    pParty->_questBits.set(static_cast<QuestBit>(185)); // Explicit fountain permissions, not campaign acquisition.
    const auto scroll = held_portal_test::hold(game);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    EXPECT_EQ(primary->header().mapName(), "out01.odm");
    EXPECT_EQ(primary->party().pCharacters[0].mana, 100);
    EXPECT_EQ(primary->party().pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_EQ(ore_test::nativeItem(primary->party().pPickedItem), scroll);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), scroll);
}

GAME_TEST(MM8HeldTownPortalProfile, DISABLED_ContinueProfile) {
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(false); // Native opening recovery belongs in departure.
    const auto primaryFiles = native_travel_test::files(true);
    const auto incoming = native_travel_test::files();
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "save000.mm8", *primary));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(330));
    ASSERT_EQ(pParty->pCharacters[0].getSkillValue(SKILL_WATER), CombinedSkillValue::none());
    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));
    const auto items = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    const auto departurePosition = pParty->pos;
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore));
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(2));
    EXPECT_EQ(pParty->pCharacters[0].mana, 80);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    const auto departure = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(departure->header().mapName(), "out01.odm");
    EXPECT_EQ(departure->party().pos.xy(), departurePosition.xy());
    EXPECT_EQ(departure->party().pCharacters[0].mana, 100); // Save precedes the native destination payment.
    EXPECT_GT(departure->party().pCharacters[0].timeToRecovery, 0_ticks); // Successful opening already recovered.
    EXPECT_EQ(departure->party().pPickedItem.itemId, ITEM_NULL); // Queued scroll had already been consumed.
    EXPECT_EQ(ore_test::ownedItems(departure->party()), items);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto arrival = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(arrival->header().mapName(), "out02.odm");
    EXPECT_EQ(arrival->party().pCharacters[0].mana, 80);
    EXPECT_EQ(arrival->party().pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(primaryFiles));
    const auto &oldAutosave = incoming.at("saves/autosave.mm8");
    if (oldAutosave) {
        ASSERT_TRUE(ufs->exists("saves/autosave.mm8.bak"));
        EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), *oldAutosave);
    }
}

GAME_TEST(MM8HeldTownPortalProfile, DISABLED_VerifyRetainedProfile) {
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(false);
    const auto files = native_travel_test::files();
    const auto primary = fortune_test::saved("save000.mm8");
    const auto departure = fortune_test::saved("autosave.mm8");
    const auto arrival = fortune_test::saved("quicksave0.mm8");
    ASSERT_EQ(primary->header().mapName(), "out01.odm");
    ASSERT_EQ(departure->header().mapName(), "out01.odm");
    ASSERT_EQ(arrival->header().mapName(), "out02.odm");
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "save000.mm8", *primary));
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(330));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "autosave.mm8", *departure));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    EXPECT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(1)); // Loading departure does not replay the pending hop.
    EXPECT_EQ(pParty->pCharacters[0].mana, 100); // Or retry its destination payment.
    ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "quicksave0.mm8", *arrival));
    EXPECT_EQ(pParty->pCharacters[0].mana, 80);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);

    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));
    pParty->pCharacters[0].mana = 7; // Separate declared insufficient-SP source after the fresh arrival load.
    const auto items = ore_test::ownedItems(*pParty);
    (void)held_portal_test::hold(game);
    ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore)); // Same-map hop still commits with insufficient SP.
    EXPECT_EQ(pParty->pCharacters[0].mana, 7);
    EXPECT_EQ(pParty->pos.xy(), nativeRavenshore.pos.toFloat().xy());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    EXPECT_EQ(pParty->pCharacters[0].mana, 7);
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true); // Fresh loaded held source also supports default-on cancel.
    (void)held_portal_test::hold(game);
    ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
    ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
    EXPECT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_EQ(pParty->pCharacters[0].mana, 7);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

GAME_TEST(MM8TravelSpells, TownPortalCancelDefersTurnOnlyWithGrayFaceFixAndCommitChargesRecoveryOnce) {
    for (bool fixed : {true, false})
        for (bool held : {true, false}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(held);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(held_portal_test::prepare(game, 100));
            engine->config->gameplay.FixMM8TownPortalRecovery.setValue(fixed);
            auto &hero = pParty->pCharacters[0];
            if (!held) {
                hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
                hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
            }
            pParty->_questBits.reset(static_cast<QuestBit>(185)); // Explicit locked-fountain fixture for refusal input.
            const auto files = native_travel_test::files();
            const auto inventory = ore_test::ownedItems(*pParty);
            const auto position = pParty->pos;
            if (held) {
                (void)held_portal_test::hold(game);
                ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
            } else {
                ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
                ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
            }
            EXPECT_EQ(hero.mana, 100);
            EXPECT_EQ(hero.timeToRecovery > 0_ticks, !fixed);
            const auto quoted = hero.timeToRecovery;
            ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound)); // A locked choice is not a commit.
            ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
            EXPECT_EQ(hero.timeToRecovery, quoted);
            ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
            EXPECT_EQ(hero.mana, 100);
            EXPECT_EQ(hero.timeToRecovery > 0_ticks, !fixed);
            EXPECT_EQ(pParty->pos.xy(), position.xy());
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(ore_test::ownedItems(*pParty), inventory); // Accepted held source stays consumed without an extra refund.
            ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
            ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));

            pParty->_questBits.set(static_cast<QuestBit>(185)); // Declared native fountain permission.
            if (held) {
                (void)held_portal_test::hold(game); // Independent acquired source for the positive commit.
                ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
            } else {
                ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
            }
            const auto openingCost = hero.timeToRecovery;
            EXPECT_EQ(openingCost > 0_ticks, !fixed);
            ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound));
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            EXPECT_EQ(hero.mana, 80);
            EXPECT_GT(hero.timeToRecovery, 0_ticks);
            if (!fixed)
                EXPECT_LE(hero.timeToRecovery, openingCost); // Native destination click cannot reset or add another recovery.
            EXPECT_EQ(pParty->pos.xy(), nativeDaggerWound.pos.toFloat().xy());
            EXPECT_EQ(ore_test::ownedItems(*pParty), inventory);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
        }
}

GAME_TEST(MM8TravelSpells, TownPortalCancelKeepsTheReadyTurnBasedActionOnlyWithGrayFaceFix) {
    for (bool fixed : {true, false})
        for (bool held : {true, false}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(held);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(held_portal_test::prepare(game, 100));
            engine->config->gameplay.FixMM8TownPortalRecovery.setValue(fixed);
            auto &hero = pParty->pCharacters[0];
            if (!held) {
                hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
                hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
            }
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Real turn-based entry and readiness.
            game.tick();
            ASSERT_TRUE(pParty->bTurnBasedModeOn);
            const auto ready = [&] {
                return pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->turns_count > 0 &&
                    pTurnEngine->turn_initiative < 100 && !pTurnEngine->pQueue.empty() &&
                    pTurnEngine->pQueue.front().uPackedID == Pid::character(0) &&
                    pTurnEngine->pQueue.front().actor_initiative == 0 && hero.timeToRecovery == 0_ticks;
            };
            // TE_ATTACK alone precedes StartTurn. Let the native queue choose the actual ready caster before
            // quoting its budget; otherwise an ordinary idle frame changes turns0/budget100 to turns1/budget98.
            for (int frame = 0; frame < 200 && !ready(); ++frame)
                game.tick();
            ASSERT_TRUE(ready());
            ASSERT_TRUE(pParty->hasActiveCharacter());
            ASSERT_EQ(pParty->activeCharacterIndex(), 0);
            const int turns = pTurnEngine->turns_count;
            const int turnBudget = pTurnEngine->turn_initiative;
            ASSERT_GT(turnBudget, 0);
            const auto recovery = pParty->pTurnBasedCharacterRecoveryTimes[0];
            if (held) {
                (void)held_portal_test::hold(game);
                ASSERT_NO_FATAL_FAILURE(held_portal_test::attempt(game, true));
            } else {
                ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
                ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
            }
            if (fixed) {
                EXPECT_EQ(hero.timeToRecovery, 0_ticks);
                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[0], recovery);
                EXPECT_EQ(pTurnEngine->turns_count, turns);
                EXPECT_EQ(pTurnEngine->turn_initiative, turnBudget);
                ASSERT_FALSE(pTurnEngine->pQueue.empty());
                EXPECT_EQ(pTurnEngine->pQueue.front().uPackedID, Pid::character(0));
                EXPECT_EQ(pTurnEngine->pQueue.front().actor_initiative, 0);
            } else {
                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[0], 0_ticks); // ApplyPlayerAction consumes the queued delay.
                EXPECT_TRUE(pTurnEngine->turn_initiative < turnBudget || pTurnEngine->turns_count > turns);
            }
            ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
            EXPECT_EQ(hero.mana, 100);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            if (fixed) {
                EXPECT_EQ(hero.timeToRecovery, 0_ticks);
                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[0], recovery);
                EXPECT_EQ(pTurnEngine->turns_count, turns);
                EXPECT_EQ(pTurnEngine->turn_initiative, turnBudget);
                EXPECT_EQ(pTurnEngine->turn_stage, TE_ATTACK); // Closing didn't consume the ready action.
            }
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
            game.tick();
            EXPECT_FALSE(pParty->bTurnBasedModeOn);
        }
}

GAME_TEST(MM8TravelSpells, LloydDepartureOptionLeavesSameMapInstallRecallAndCancelCostsIndependentForLearnedAndHeldSources) {
    const bool initial = engine->config->gameplay.FixMM8LloydDepartureSave.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8LloydDepartureSave.setValue(initial));
    for (bool fixed : {true, false}) {
        for (bool held : {false, true}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(held);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
            engine->config->debug.AllMagic.setValue(false);
            engine->config->gameplay.FixMM8LloydDepartureSave.setValue(fixed);
            auto &hero = pParty->pCharacters[0];
            const auto incoming = native_travel_test::files();
            const auto initialBeacons = beaconOwnerProbe();
            const auto open = [&] {
                if (held) {
                    (void)native_travel_test::holdLloyd(game);
                    ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, 5));
                } else {
                    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
                }
            };
            ASSERT_NO_FATAL_FAILURE(open());
            ASSERT_NO_FATAL_FAILURE(native_travel_test::closeLloyd(game));
            EXPECT_EQ(hero.mana, 100);
            EXPECT_EQ(hero.timeToRecovery, 0_ticks);
            EXPECT_EQ(beaconOwnerProbe(), initialBeacons);
            ASSERT_NO_FATAL_FAILURE(open());
            game.pressGuiButton("LloydsBook_Slot0");
            game.tick(2);
            ASSERT_TRUE(hero.vBeacons[0]);
            const int cost = held ? 0 : 30; // Independent native MM8 Lloyd fee, not Town Portal's20.
            EXPECT_EQ(hero.mana, 100 - cost);
            EXPECT_GT(hero.timeToRecovery, 0_ticks);
            const Vec3f beaconPosition = hero.vBeacons[0]->_partyPos;
            ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
            pParty->pos.x += 100; // Declared same-map separation, not a second beacon or travel acquisition.
            const auto installed = beaconOwnerProbe();
            ASSERT_NO_FATAL_FAILURE(open());
            game.pressGuiButton("LloydsBook_RecallTab");
            game.tick();
            game.pressGuiButton("LloydsBook_Slot0");
            game.tick(2);
            EXPECT_EQ(pParty->pos.xy(), beaconPosition.xy());
            EXPECT_EQ(hero.mana, 100 - 2 * cost);
            EXPECT_GT(hero.timeToRecovery, 0_ticks);
            EXPECT_EQ(beaconOwnerProbe(), installed);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(incoming)); // Neither install, Close nor same-map recall saves.
        }
    }
}

GAME_TEST(MM8LloydDepartureProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->gameplay.FixMM8LloydDepartureSave.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON));
    auto &hero = pParty->pCharacters[0];
    hero.mana = 200; // Declared funds/progression and fountain permissions; not natural training or fountain acquisition.
    ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
    game.pressGuiButton("LloydsBook_Slot0");
    game.tick(2);
    ASSERT_TRUE(hero.vBeacons[0]);
    EXPECT_EQ(hero.mana, 170);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
    pParty->_questBits.set(static_cast<QuestBit>(180));
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore)); // Actual cross-map book input, retaining the original beacon.
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(2));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    hero.mana = 100; // Independent exact recall-funds fixture after the distinct travel transaction.
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    EXPECT_EQ(primary->header().mapName(), "out02.odm");
    EXPECT_EQ(primary->party().pCharacters[0].mana, 100);
    EXPECT_EQ(primary->party().pCharacters[0].timeToRecovery, 0_ticks);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(primary->party(), *pParty));
}

GAME_TEST(MM8LloydDepartureProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true); // Isolate snapshot ownership from unrelated native-map encounter damage.
    const auto primary = fortune_test::saved("save000.mm8");
    const auto primaryFiles = native_travel_test::files(true);
    std::string nativeDeparture;
    // Independent ordinary loads compare each source and policy; final learned recall retains the paid native backup.
    for (bool held : {true, false}) {
      for (bool fixed : {false, true}) {
        SCOPED_TRACE(held);
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8LloydDepartureSave.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, "save000.mm8", *primary));
        auto &hero = pParty->pCharacters[0];
        ASSERT_EQ(hero.mana, 100);
        const Vec3f departure = pParty->pos;
        if (held) {
            (void)native_travel_test::holdLloyd(game); // Declared separate source acquisition for this loaded baseline.
            ASSERT_NO_FATAL_FAILURE(native_travel_test::openHeldLloyd(game, 5));
        } else {
            ASSERT_NO_FATAL_FAILURE(openLearnedLloyd(game));
        }
        game.pressGuiButton("LloydsBook_RecallTab");
        game.tick();
        game.pressGuiButton("LloydsBook_Slot0");
        game.skipLoadingScreen();
        ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(1));
        const int paid = held ? 100 : 70;
        EXPECT_EQ(hero.mana, paid);
        const auto saved = fortune_test::saved("autosave.mm8");
        EXPECT_EQ(saved->header().mapName(), "out02.odm");
        EXPECT_EQ(saved->party().pos.xy(), departure.xy());
        EXPECT_EQ(saved->party().pCharacters[0].mana, fixed ? 100 : paid);
        if (fixed) {
            EXPECT_EQ(saved->party().pCharacters[0].timeToRecovery, 0_ticks);
            ASSERT_TRUE(ufs->exists("saves/autosave.mm8.bak"));
            EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), nativeDeparture);
        } else {
            EXPECT_GT(saved->party().pCharacters[0].timeToRecovery, 0_ticks);
            nativeDeparture = ufs->read("saves/autosave.mm8").str();
        }
        ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(saved->party(), primary->party()));
        ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
        EXPECT_EQ(hero.mana, paid); // No later queued second charge after the real load/arrival.
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(saved->party().pPickedItem.itemId, ITEM_NULL); // Held source was consumed before either snapshot.
        ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(primaryFiles));
      }
    }
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto arrival = fortune_test::saved("quicksave0.mm8");
    EXPECT_EQ(arrival->header().mapName(), "out01.odm");
    EXPECT_EQ(arrival->party().pCharacters[0].mana, 70);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::expectBeacons(arrival->party(), primary->party()));
}

GAME_TEST(MM8LloydDepartureProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    const auto primary = fortune_test::saved("save000.mm8");
    const auto departure = fortune_test::saved("autosave.mm8");
    const auto arrival = fortune_test::saved("quicksave0.mm8");
    const MM8StagedSession nativeDeparture(ufs->read("saves/autosave.mm8.bak"), engine->_mm8SessionResources->view());
    EXPECT_EQ(nativeDeparture.header().mapName(), "out02.odm");
    EXPECT_EQ(nativeDeparture.party().pCharacters[0].mana, 70);
    EXPECT_GT(nativeDeparture.party().pCharacters[0].timeToRecovery, 0_ticks);
    const auto files = native_travel_test::files();
    for (const auto &[name, saved] : std::array<std::pair<std::string_view, const MM8StagedSession *>, 3>{{
            {"save000.mm8", primary.get()}, {"autosave.mm8", departure.get()}, {"quicksave0.mm8", arrival.get()}}}) {
        ASSERT_NO_FATAL_FAILURE(native_travel_test::load(game, name, *saved));
        const auto position = pParty->pos.xy();
        const auto map = engine->_currentLoadedMapId;
        const int mana = pParty->pCharacters[0].mana;
        game.tick(8);
        EXPECT_EQ(engine->_currentLoadedMapId, map);
        EXPECT_EQ(pParty->pos.xy(), position);
        EXPECT_EQ(pParty->pCharacters[0].mana, mana); // Loading departure never replays an uncommitted recall.
        ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
    }
}


namespace travel_restriction_test {
constexpr std::array<size_t, 5> roster = {0, 7, 11, 28, 49};
int attempts = 0;

class Boundary : public EngineCallObserver {
 public:
    Boundary(bool held, PartyFlags flags, unsigned seed)
        : old(engine->callObserver), message(held ? UIMSG_SpellScrollUse : UIMSG_CastSpellFromBook), flags(flags), seed(seed) {
        engine->callObserver = this;
    }
    ~Boundary() override { engine->callObserver = old; }
    int hits = 0;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) && *static_cast<const UIMessageType *>(data) == message) {
            ++hits;
            gameTimer->setPaused(true); // Install the declared alert/airborne state at the actual effect boundary.
            pParty->uFlags &= ~(PARTY_FLAG_ALERT_RED_OR_YELLOW | PARTY_FLAG_AIRBORNE | PARTY_FLAG_JUMPING);
            pParty->uFlags |= flags;
            engine->_statusBar->clearAll();
            application->component<EngineRandomComponent>()->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, seed});
        }
        if (old)
            old->dispatch(call, type, data);
    }
    EngineCallObserver *old;
    UIMessageType message;
    PartyFlags flags;
    unsigned seed;
};

class TownCommit : public EngineCallObserver {
 public:
    TownCommit() : old(engine->callObserver) { engine->callObserver = this; }
    ~TownCommit() override { engine->callObserver = old; }
    int hits = 0;
    Vec3f position;
    int yaw = 0;
    int pitch = 0;
    int fallStart = 0;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) &&
            *static_cast<const UIMessageType *>(data) == UIMSG_Escape &&
            pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType == WINDOW_TOWN_PORTAL) {
            ++hits; // Observe the committed native placement before closing the book resumes floor collision.
            position = pParty->pos;
            yaw = pParty->_viewYaw;
            pitch = pParty->_viewPitch;
            fallStart = pParty->uFallStartZ;
        }
        if (old)
            old->dispatch(call, type, data);
    }
    EngineCallObserver *old;
};

void site(EngineController &game, MapId map, Vec3f position) {
    game.goToGame();
    pParty->takeHoldingItem();
    if (engine->_currentLoadedMapId != map) {
        if (position == Vec3f()) {
            game.runGameRoutine([map] {
                engine->_pendingTransition = MapDestination(map, MAP_START_POINT_PARTY);
                engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
                uGameState = GAME_STATE_CHANGE_LOCATION;
                onMapLeave();
            });
            game.tick();
            game.skipLoadingScreen();
        } else {
            game.teleportTo(map, position, 0); // Declared environmental prerequisite, not a walked route.
        }
    }
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Disabled;
    pSpriteObjects.clear();
    pParty->bFlying = false;
    pParty->velocity = {};
    pParty->uFlags &= ~(PARTY_FLAG_ALERT_RED_OR_YELLOW | PARTY_FLAG_AIRBORNE | PARTY_FLAG_JUMPING);
    for (PartyBuff key : {PARTY_BUFF_FLY, PARTY_BUFF_WATER_WALK, PARTY_BUFF_FEATHER_FALL})
        pParty->pPartyBuffs[key].Reset();
    gameTimer->setPaused(true);
    EXPECT_FALSE(engine->IsUnderwater()); // The native MM8 map loader never acquires MM7's underwater UI state.
}

void cast(EngineController &game, int caster, SpellId spell, bool held, Mastery learned, PartyFlags flags,
          unsigned seed, unsigned draws, WindowType window, int fee, bool recovery, std::optional<LstrId> failure = {}, bool zeroMax = false) {
    game.goToGame();
    auto &body = pParty->pCharacters[caster];
    body.classType = zeroMax ? CLASS_MM8_KNIGHT : CLASS_MM8_LICH;
    body.mm8ClassForm.reset();
    body.conditions.resetAll();
    body.health = 1000;
    body.mana = zeroMax ? 0 : 1000;
    body.timeToRecovery = 0_ticks;
    body.setSkillValue(SKILL_AIR, CombinedSkillValue(5, learned));
    body.setSkillValue(SKILL_WATER, CombinedSkillValue(5, learned));
    body.setSpellKnown(spell);
    pParty->setActiveCharacterIndex(caster);
    EXPECT_EQ(body.GetMaxMana() == 0, zeroMax);
    const int mana = body.mana;
    const auto bags = ore_test::ownedItems(*pParty);
    const auto beacons = beaconOwnerProbe();
    const auto files = native_travel_test::files();
    const MapId map = engine->_currentLoadedMapId;
    const auto gold = pParty->GetGold();
    Boundary boundary(held, flags, seed);
    if (held) {
        Item scroll;
        const ItemId source = static_cast<ItemId>(299 + std::to_underlying(spell));
        ASSERT_EQ(mm8::spellForScroll(source), spell);
        mm8::setItemIdIntoNull(&scroll, source, 0x80000005u);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        scroll.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xC7);
        pParty->setHoldingItem(scroll); // Declared source acquisition, never an earned-loot claim.
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(caster) + Pointi(31, 40));
        game.tick(3);
    } else {
        game.castSpell(caster, spell);
        game.tick(2);
    }
    ++attempts;
    ASSERT_EQ(boundary.hits, 1);
    ASSERT_EQ(pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL, window);
    EXPECT_EQ(body.mana, mana - fee);
    EXPECT_EQ(body.timeToRecovery > 0_ticks, recovery);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(),
              (GameplayRandomState{RANDOM_ENGINE_SEQUENTIAL, {}, seed + draws}));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // Admitted effect failure consumes its source without a queue refund.
    EXPECT_EQ(ore_test::ownedItems(*pParty), bags);
    EXPECT_EQ(beaconOwnerProbe(), beacons);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(engine->_currentLoadedMapId, map);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
    if (failure)
        EXPECT_EQ(engine->_statusBar->get(), localization->str(*failure));
}
} // namespace travel_restriction_test

GAME_TEST(MM8TravelSpells, ActualEnvironmentalEncounterAndDestinationInputsKeepNativeCostsRefusalsAndRandomDraws) {
    namespace tr = travel_restriction_test;
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_TOWN_PORTAL));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(false); // Native opening-recovery contract, fixed-mode reuse is separate.
    pack_test::setOrder(tr::roster, 0);
    for (auto &body : pParty->pCharacters) {
        body.classType = CLASS_MM8_LICH;
        body.mm8ClassForm.reset();
        body.conditions.resetAll();
        body.health = 1000;
        body.timeToRecovery = 0_ticks;
    }
    auto *random = application->component<EngineRandomComponent>();
    const auto previous = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    tr::attempts = 0;
    const MapId outdoor = pMapTable->GetMapInfo("out01.odm");
    const MapId indoor = pMapTable->GetMapInfo("d05.blv");
    const MapId arena = pMapTable->GetMapInfo("d42.blv");
    const Vec3f outside = pParty->pos;
    const Vec3f inside(0, 0, 0); // The controller obtains a native entrance when only the map is material to the cast.
    ASSERT_NO_FATAL_FAILURE(tr::site(game, outdoor, outside));
    struct PortalRow { Mastery mastery; PartyFlags alerts; unsigned seed; bool opens; unsigned draws; };
    const std::array portalRows = {
        PortalRow{MASTERY_MASTER, {}, 0, true, 1}, PortalRow{MASTERY_MASTER, {}, 60, false, 1},
        PortalRow{MASTERY_MASTER, PARTY_FLAG_ALERT_RED, 0, false, 0},
        PortalRow{MASTERY_MASTER, PARTY_FLAG_ALERT_YELLOW, 0, false, 0},
        PortalRow{MASTERY_GRANDMASTER, {}, 60, true, 1},
        PortalRow{MASTERY_GRANDMASTER, PARTY_FLAG_ALERT_RED, 60, true, 1},
        PortalRow{MASTERY_GRANDMASTER, PARTY_FLAG_ALERT_YELLOW, 60, true, 1},
    };
    for (int caster : {0, 4})
        for (bool held : {false, true})
            for (const auto &row : portalRows) {
                if (held && row.mastery == MASTERY_GRANDMASTER)
                    continue; // A native scroll always supplies Master5, regardless of the reader's learned mastery.
                SCOPED_TRACE(fmt::format("portal caster{} held{} mastery{} alerts{}", caster, held,
                                        std::to_underlying(row.mastery), static_cast<int>(row.alerts)));
                ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_WATER_TOWN_PORTAL, held, row.mastery, row.alerts,
                                                row.seed, row.draws, row.opens ? WINDOW_TOWN_PORTAL : WINDOW_NULL, 0, row.opens,
                                                row.opens ? std::nullopt : std::optional(LSTR_SPELL_FAILED)));
                if (row.opens)
                    ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
            }

    for (const auto &[map, position] : std::array{std::pair(outdoor, outside), std::pair(indoor, inside), std::pair(arena, Vec3f(3840, 2880, 193))}) {
        ASSERT_NO_FATAL_FAILURE(tr::site(game, map, position));
        for (int caster : {0, 4})
            for (bool held : {false, true}) {
                SCOPED_TRACE(fmt::format("lloyd map{} caster{} held{}", std::to_underlying(map), caster, held));
                const bool allowed = map != arena;
                ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_WATER_LLOYDS_BEACON, held, MASTERY_MASTER, {}, 0, 0,
                                                allowed ? WINDOW_LLOYDS_BEACON : WINDOW_NULL, 0, false,
                                                allowed ? std::nullopt : std::optional(LSTR_SPELL_FAILED)));
                if (allowed)
                    ASSERT_NO_FATAL_FAILURE(native_travel_test::closeLloyd(game));
            }
    }
    ASSERT_NO_FATAL_FAILURE(tr::site(game, outdoor, outside));
    for (int caster : {0, 4})
        for (bool held : {false, true})
            for (bool airborne : {false, true}) {
                SCOPED_TRACE(fmt::format("jump caster{} held{} airborne{}", caster, held, airborne));
                pParty->velocity = {};
                ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_AIR_JUMP, held, MASTERY_MASTER,
                                                airborne ? PARTY_FLAG_AIRBORNE : PartyFlags(), 0, 0, WINDOW_NULL,
                                                !held && !airborne ? 5 : 0, true,
                                                airborne ? std::optional(LSTR_CANT_CAST_JUMP_WHILE_AIRBORNE) : std::nullopt));
                EXPECT_EQ(pParty->velocity.z, airborne ? 0 : 1000);
            }
    for (const auto &[map, position] : std::array{std::pair(outdoor, outside), std::pair(indoor, inside)}) {
        ASSERT_NO_FATAL_FAILURE(tr::site(game, map, position));
        for (int caster : {0, 4})
            for (bool held : {false, true}) {
                SCOPED_TRACE(fmt::format("movement map{} caster{} held{}", std::to_underlying(map), caster, held));
                pParty->pPartyBuffs[PARTY_BUFF_FLY].Reset();
                ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_AIR_FLY, held, MASTERY_MASTER, {}, 0, 0, WINDOW_NULL,
                                                !held && map == outdoor ? 25 : 0, true,
                                                map == indoor ? std::optional(LSTR_CAN_NOT_CAST_FLY_INDOORS) : std::nullopt));
                EXPECT_EQ(pParty->FlyActive(), map == outdoor);
                pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Reset();
                ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_WATER_WATER_WALK, held, MASTERY_MASTER, {}, 0, 0,
                                                WINDOW_NULL, held ? 0 : 5, true));
                EXPECT_TRUE(pParty->WaterWalkActive()); // Native Water Walk has no indoor restriction.
                if (map == indoor) {
                    pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Reset();
                    ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_AIR_FEATHER_FALL, held, MASTERY_MASTER, {}, 0, 0,
                                                    WINDOW_NULL, held ? 0 : 2, true));
                    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Active());
                }
            }
    }
    ASSERT_NO_FATAL_FAILURE(tr::site(game, outdoor, outside));
    for (int caster : {0, 4})
        for (SpellId spell : {SPELL_AIR_FLY, SPELL_WATER_WATER_WALK}) {
            SCOPED_TRACE(fmt::format("zero max SP caster{} spell{}", caster, std::to_underlying(spell)));
            ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, spell, true, MASTERY_MASTER, {}, 0, 0,
                                            WINDOW_NULL, 0, true, LSTR_SPELL_FAILED, true));
        }

    // Independent original six-town table, including the native indoor destination. No fountain acquisition claim.
    const std::array<mm8::TownPortalTown, 6> towns = {{
        {{-8, 15447, 448}, 512, 0, 3, 181, {269, 36}}, {{10296, -12283, 1}, 0, 0, 2, 180, {274, 174}},
        {{-1632, -1630, -2239}, 776, 0, 35, 184, {14, 298}}, {{2579, -1597, 384}, 512, 0, 13, 183, {204, 348}},
        {{-7088, -15860, 97}, 0, 0, 6, 182, {444, 127}}, {{7924, 5335, 737}, 897, 0, 1, 185, {460, 303}},
    }};
    int choices = 0;
    for (size_t town = 0; town < towns.size(); ++town) {
        SCOPED_TRACE(town);
        const auto &expected = towns[town];
        ASSERT_NO_FATAL_FAILURE(expectNativeTown(mm8::travelRules().townPortal[town], expected));
        ASSERT_NO_FATAL_FAILURE(tr::site(game, static_cast<MapId>(expected.map), expected.pos.toFloat()));
        pParty->_questBits.reset(static_cast<QuestBit>(expected.questBit));
        const int caster = town % 2 ? 4 : 0;
        auto &source = pParty->pCharacters[caster];
        ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_WATER_TOWN_PORTAL, false, MASTERY_GRANDMASTER,
                                        {}, 60, 1, WINDOW_TOWN_PORTAL, 0, true));
        const auto position = pParty->pos;
        const auto files = native_travel_test::files();
        const auto openingRecovery = source.timeToRecovery;
        ASSERT_NO_FATAL_FAILURE(clickTown(game, expected));
        ++choices;
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        EXPECT_EQ(pParty->pos, position);
        EXPECT_EQ(source.mana, 1000);
        EXPECT_EQ(source.timeToRecovery, openingRecovery);
        ASSERT_NO_FATAL_FAILURE(held_portal_test::close(game));
        pParty->_questBits.set(static_cast<QuestBit>(expected.questBit));
        ASSERT_NO_FATAL_FAILURE(tr::cast(game, caster, SPELL_WATER_TOWN_PORTAL, false, MASTERY_GRANDMASTER,
                                        {}, 60, 1, WINDOW_TOWN_PORTAL, 0, true)); // Reopen to construct the newly available marker.
        const auto recovery = source.timeToRecovery;
        tr::TownCommit commit;
        ASSERT_NO_FATAL_FAILURE(clickTown(game, expected));
        ++choices;
        ASSERT_EQ(commit.hits, 1);
        EXPECT_EQ(commit.position, expected.pos.toFloat());
        EXPECT_EQ(commit.yaw, expected.yaw);
        EXPECT_EQ(commit.pitch, expected.pitch);
        EXPECT_EQ(commit.fallStart, expected.pos.z);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(pParty->pos.xy(), expected.pos.toFloat().xy());
        EXPECT_EQ(pParty->_viewYaw, expected.yaw);
        EXPECT_EQ(pParty->_viewPitch, expected.pitch);
        EXPECT_EQ(source.mana, 980);
        EXPECT_LE(source.timeToRecovery, recovery);
        ASSERT_NO_FATAL_FAILURE(native_travel_test::unchanged(files));
    }
    EXPECT_EQ(tr::attempts, 78);
    EXPECT_EQ(choices, 12);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_travel_cast_attempts", tr::attempts);
    testing::Test::RecordProperty("native_locked_and_unlocked_town_choices", choices);
}

namespace turn_travel_boundary_test {
class Interned {
 public:
    int operator()(std::optional<std::string> bytes) {
        if (!bytes)
            return -1;
        const auto found = std::ranges::find(_values, *bytes);
        if (found != _values.end())
            return static_cast<int>(found - _values.begin());
        _values.push_back(std::move(*bytes));
        return static_cast<int>(_values.size()) - 1;
    }

    const std::string &at(int id) const {
        return _values.at(id);
    }

 private:
    std::vector<std::string> _values;
};

static std::optional<std::string> saveBytes(std::string_view name) {
    const auto path = fmt::format("saves/{}", name);
    return ufs->exists(path) ? std::optional<std::string>(ufs->read(path).str()) : std::nullopt;
}

static std::optional<std::string> receiptBytes() {
    const auto packet = retainMM8SessionPacket(*pParty);
    if (!packet)
        return std::nullopt;
    Blob bytes;
    serialize(*packet, &bytes);
    return std::string(bytes.str());
}

static std::optional<std::string> parkedBytes(const std::string &name) {
    const auto found = pMapDeltas.find(name);
    return found == pMapDeltas.end() ? std::nullopt : std::optional<std::string>(found->second.str());
}

static void enterReadyTurn(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    const auto ready = [] {
        return pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->turns_count > 0 && !pTurnEngine->pQueue.empty() &&
            pTurnEngine->pQueue.front().uPackedID == Pid::character(0) && pTurnEngine->pQueue.front().actor_initiative == 0 &&
            pParty->pCharacters[0].timeToRecovery == 0_ticks;
    };
    for (int frame = 0; frame < 200 && !ready(); ++frame)
        game.tick(); // The native queue hands the turn to the ready caster.
    ASSERT_TRUE(ready());
}

static void leaveTurn(EngineController &game) {
    for (int frame = 0; frame < 200 && pParty->bTurnBasedModeOn; ++frame) {
        if (current_screen_type == SCREEN_GAME && (pTurnEngine->turn_stage == TE_MOVEMENT ||
            (!pTurnEngine->pQueue.empty() && pTurnEngine->pQueue.front().uPackedID.type() == OBJECT_Character)))
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
}
} // namespace turn_travel_boundary_test

GAME_TEST(MM8TurnTravelBoundaryProfile, DISABLED_WriteProfile) {
    // A cross-map Town Portal chosen in turn-based combat refuses its durable autosave, keeps the earlier autosave,
    // backup and backing receipt, and still parks the departing map in RAM for the next admitted autosave.
    namespace tt = turn_travel_boundary_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_TOWN_PORTAL));
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    pParty->_questBits.set(static_cast<QuestBit>(nativeRavenshore.questBit));
    pParty->_questBits.set(static_cast<QuestBit>(nativeDaggerWound.questBit)); // Declared fountain permissions, not walked acquisition.
    const MapId departure = static_cast<MapId>(nativeDaggerWound.map);
    const MapId destination = static_cast<MapId>(nativeRavenshore.map);
    ASSERT_EQ(engine->_currentLoadedMapId, departure);
    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));

    // Two settled real-time hops give the refusal an existing autosave, backup and backing receipt.
    for (const mm8::TownPortalTown *town : {&nativeRavenshore, &nativeDaggerWound}) {
        ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        ASSERT_NO_FATAL_FAILURE(clickTown(game, *town));
        game.skipLoadingScreen();
        ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(town->map));
        ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    }
    ASSERT_EQ(hero.mana, 60); // Two learned Grandmaster destination payments.
    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));
    const auto baseline = fortune_test::saved("autosave.mm8");
    ASSERT_EQ(baseline->header().mapName(), "out02.odm");

    const std::string departureDelta = "out01.ddm";
    const auto autosave = tt::saveBytes("autosave.mm8");
    const auto backup = tt::saveBytes("autosave.mm8.bak");
    const auto receipt = tt::receiptBytes();
    const auto parked = tt::parkedBytes(departureDelta);
    ASSERT_TRUE(autosave && backup && receipt && parked);
    const auto files = std::make_shared<tt::Interned>();
    const auto receipts = std::make_shared<tt::Interned>();
    const auto deltas = std::make_shared<tt::Interned>();
    ASSERT_EQ((*files)(autosave), 0);
    ASSERT_EQ((*files)(backup), 1);
    ASSERT_EQ((*receipts)(receipt), 0);
    ASSERT_EQ((*deltas)(parked), 0);
    const uint64_t generation = mm8SessionBackingGeneration();
    const std::string selection = engine->_lastLoadedSaveFileName;
    const auto items = ore_test::ownedItems(*pParty);
    const Time settled = pParty->GetPlayingTime();
    const int mana = hero.mana;
    const std::string refused(mm8::turnBasedSaveRefusal);

    // Autosave, backup, receipt and parked departure identities, numbered in first-seen order.
    auto durableTape = tapes.custom([files, receipts, deltas, departureDelta] {
        return std::tuple((*files)(tt::saveBytes("autosave.mm8")), (*files)(tt::saveBytes("autosave.mm8.bak")),
                          (*receipts)(tt::receiptBytes()), (*deltas)(tt::parkedBytes(departureDelta)));
    });
    auto generationTape = tapes.custom([] { return mm8SessionBackingGeneration(); });
    auto selectionTape = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto itemsTape = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto mapTape = tapes.map();
    auto turnTape = tapes.turnBasedMode();
    auto timeTape = tapes.time();
    auto statusTape = tapes.statusBar();
    auto manaTape = charTapes.mp(0);
    test.startTaping();
    game.tick(); // Record the settled baseline before the input changes it.

    ASSERT_NO_FATAL_FAILURE(tt::enterReadyTurn(game));
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore));
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, destination);
    testing::Test::RecordProperty("turn_based_after_refused_arrival", pParty->bTurnBasedModeOn ? 1 : 0);
    ASSERT_NO_FATAL_FAILURE(tt::leaveTurn(game));
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));

    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound)); // Ordinary real-time retry from the refused arrival.
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, departure);

    EXPECT_EQ(durableTape, tape(std::tuple(0, 1, 0, 0), std::tuple(0, 1, 0, 1), std::tuple(2, 0, 1, 1)));
    EXPECT_EQ(generationTape.size(), 2u);
    EXPECT_EQ(generationTape.front(), generation);
    EXPECT_EQ(selectionTape, tape(selection));
    EXPECT_EQ(itemsTape, tape(items));
    EXPECT_EQ(mapTape, tape(departure, destination, departure));
    EXPECT_EQ(turnTape, tape(false, true, false));
    EXPECT_TRUE(timeTape.front() >= settled);
    EXPECT_TRUE(std::is_sorted(timeTape.begin(), timeTape.end()));
    EXPECT_EQ(statusTape.count(refused), 1u);
    EXPECT_EQ(manaTape, tape(mana, mana - 20, mana - 40)); // Each committed destination pays after its departure boundary.

    const auto retried = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(retried->header().mapName(), "out02.odm");
    EXPECT_EQ(retried->party().pCharacters[0].mana, mana - 20);
    EXPECT_TRUE(retried->originalPacket().read(departureDelta).str() == deltas->at(1)) << "Retry must publish the refused hop's parked departure";
}

GAME_TEST(MM8WriteFailureTravelProfile, DISABLED_WriteProfile) {
    // A failed ordinary departure write preserves durable bytes and still parks its source for the next retry.
    namespace tt = turn_travel_boundary_test;
    const auto profile = mm8::startupSessionProfile();
    ASSERT_TRUE(profile);
    engine->config->gameplay.FixMM8TownPortalRecovery.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createWaterCaster(game, SPELL_WATER_TOWN_PORTAL));
    engine->config->debug.NoDamage.setValue(true);
    auto &hero = pParty->pCharacters[0];
    pParty->_questBits.set(static_cast<QuestBit>(nativeRavenshore.questBit));
    pParty->_questBits.set(static_cast<QuestBit>(nativeDaggerWound.questBit)); // Declared fountain permissions, not walked acquisition.
    const MapId departure = static_cast<MapId>(nativeDaggerWound.map);
    const MapId destination = static_cast<MapId>(nativeRavenshore.map);
    ASSERT_EQ(engine->_currentLoadedMapId, departure);
    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));

    // Two settled real-time hops give the refusal an existing autosave, backup and backing receipt.
    for (const mm8::TownPortalTown *town : {&nativeRavenshore, &nativeDaggerWound}) {
        ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
        ASSERT_NO_FATAL_FAILURE(clickTown(game, *town));
        game.skipLoadingScreen();
        ASSERT_EQ(engine->_currentLoadedMapId, static_cast<MapId>(town->map));
        ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));
    }
    ASSERT_EQ(hero.mana, 60); // Two learned Grandmaster destination payments.
    ASSERT_NO_FATAL_FAILURE(held_portal_test::safeSite(game));
    const auto baseline = fortune_test::saved("autosave.mm8");
    ASSERT_EQ(baseline->header().mapName(), "out02.odm");

    const std::string departureDelta = "out01.ddm";
    const auto autosave = tt::saveBytes("autosave.mm8");
    const auto backup = tt::saveBytes("autosave.mm8.bak");
    const auto receipt = tt::receiptBytes();
    const auto parked = tt::parkedBytes(departureDelta);
    ASSERT_TRUE(autosave && backup && receipt && parked);
    const auto files = std::make_shared<tt::Interned>();
    const auto receipts = std::make_shared<tt::Interned>();
    const auto deltas = std::make_shared<tt::Interned>();
    ASSERT_EQ((*files)(autosave), 0);
    ASSERT_EQ((*files)(backup), 1);
    ASSERT_EQ((*receipts)(receipt), 0);
    ASSERT_EQ((*deltas)(parked), 0);
    const uint64_t generation = mm8SessionBackingGeneration();
    const std::string selection = engine->_lastLoadedSaveFileName;
    const auto items = ore_test::ownedItems(*pParty);
    const Time settled = pParty->GetPlayingTime();
    const int mana = hero.mana;
    const std::string refused = "MM8 save could not be confirmed.";

    // Autosave, backup, receipt and parked departure identities, numbered in first-seen order.
    auto durableTape = tapes.custom([files, receipts, deltas, departureDelta] {
        return std::tuple((*files)(tt::saveBytes("autosave.mm8")), (*files)(tt::saveBytes("autosave.mm8.bak")),
                          (*receipts)(tt::receiptBytes()), (*deltas)(tt::parkedBytes(departureDelta)));
    });
    auto generationTape = tapes.custom([] { return mm8SessionBackingGeneration(); });
    auto selectionTape = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto itemsTape = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto mapTape = tapes.map();
    auto turnTape = tapes.turnBasedMode();
    auto timeTape = tapes.time();
    auto statusTape = tapes.statusBar();
    auto manaTape = charTapes.mp(0);
    test.startTaping();
    game.tick(); // Record the settled baseline before the input changes it.

    const auto saves = *profile / "saves";
    ASSERT_TRUE(std::filesystem::is_directory(std::filesystem::symlink_status(saves)));
    const auto originalMode = std::filesystem::status(saves).permissions();
    ScopeGuard restoreMode([&] {
        std::error_code ignored;
        std::filesystem::permissions(saves, originalMode, ignored);
    });
    const auto writeBits = std::filesystem::perms::owner_write | std::filesystem::perms::group_write | std::filesystem::perms::others_write;
    std::filesystem::permissions(saves, originalMode & ~writeBits);
    ASSERT_EQ(std::filesystem::status(saves).permissions() & writeBits, std::filesystem::perms::none);
    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeRavenshore));
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, destination);
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    std::filesystem::permissions(saves, originalMode);
    ASSERT_EQ(std::filesystem::status(saves).permissions(), originalMode);
    ASSERT_NO_FATAL_FAILURE(native_travel_test::settle(game));

    ASSERT_NO_FATAL_FAILURE(openTownPortalBook(game));
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    ASSERT_NO_FATAL_FAILURE(clickTown(game, nativeDaggerWound)); // Ordinary real-time retry from the refused arrival.
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, departure);

    EXPECT_EQ(durableTape, tape(std::tuple(0, 1, 0, 0), std::tuple(0, 1, 0, 1), std::tuple(2, 0, 1, 1)));
    EXPECT_EQ(generationTape.size(), 2u);
    EXPECT_EQ(generationTape.front(), generation);
    EXPECT_EQ(selectionTape, tape(selection));
    EXPECT_EQ(itemsTape, tape(items));
    EXPECT_EQ(mapTape, tape(departure, destination, departure));
    EXPECT_EQ(turnTape, tape(false));
    EXPECT_TRUE(timeTape.front() >= settled);
    EXPECT_TRUE(std::is_sorted(timeTape.begin(), timeTape.end()));
    EXPECT_EQ(statusTape.count(refused), 1u);
    EXPECT_EQ(manaTape, tape(mana, mana - 20, mana - 40)); // Each committed destination pays after its departure boundary.

    const auto retried = fortune_test::saved("autosave.mm8");
    EXPECT_EQ(retried->header().mapName(), "out02.odm");
    EXPECT_EQ(retried->party().pCharacters[0].mana, mana - 20);
    EXPECT_TRUE(retried->originalPacket().read(departureDelta).str() == deltas->at(1)) << "Retry must publish the refused hop's parked departure";
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_paid_portal_commits", 4);
    testing::Test::RecordProperty("ordinary_write_failure_windows", 1);
}
