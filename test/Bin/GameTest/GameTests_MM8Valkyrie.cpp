#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DragoonTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8Valkyrie.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Image/Image.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace dt = dragoon_test;

namespace {
constexpr HouseId adventurersInn = static_cast<HouseId>(185); // MM8 opens this Inn from both Dagger Wound and Ravenshore.
constexpr int ravenshoreInnDoor = 209;
const Color portraitColor(180, 40, 200);

bool enabled() {
    if (mm8::mods::dragoonClassEnabled(GameTitle::MM8))
        return true;
    const auto *recruits = engine->_mm8SessionResources->view().customRecruits;
    EXPECT_TRUE(!recruits || !recruits->findDefinition(mm8::valkyrieDefinitionId));
    return false; // Positive cases require the startup opt-in.
}

void enterRavenshoreInn(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out02.odm", adventurersInn, ravenshoreInnDoor);
}

bool valkyrieOffered() {
    return std::ranges::any_of(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == "Valkyrie";
    });
}

std::optional<size_t> valkyrieRoster() {
    return pParty->pCharacters.mm8RosterForInstance(mm8::valkyrieInstanceId);
}

void hireValkyrie(EngineController &game) {
    enterRavenshoreInn(game);
    pack_test::selectRetained(game, "Valkyrie");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), valkyrieRoster());
    game.goToGame();
}

mm8::AppearanceCatalog valkyrieLook() {
    const mm8::AppearanceModelRef modelRef{"test:valkyrie-model", 1};
    const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, modelRef, 3, *pItemTable);
    const auto body = RgbaImage::solid(Color(90, 90, 160), 40, 120);
    const auto portrait = RgbaImage::solid(portraitColor, 59, 79);
    const auto bust = RgbaImage::solid(Color(60, 70, 80), 63, 73);
    const auto background = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    mm8::AppearanceModelDefinition model{modelRef, {173, 378}, {}, {}};
    for (const auto &pose : contract.poses)
        model.poses.push_back({pose, {{{"test:valkyrie-body", std::nullopt}, {60, 100}}}});
    for (const auto &key : contract.equipment) {
        if (std::ranges::contains(contract.mayHide, key))
            model.equipment.push_back({key, {}, std::nullopt, true});
        else
            model.equipment.push_back({key, {}, Recti(12, 40, 24, 24)});
    }
    mm8::AppearanceDefinition definition;
    definition.identity = {3, mm8::AppearanceRef{std::string(mm8::valkyrieAppearanceId), 1}};
    definition.name = "Valkyrie test look";
    definition.model = modelRef;
    definition.portraits.fill({"test:valkyrie-portrait", std::nullopt});
    definition.innBust = {"test:valkyrie-bust", std::nullopt};
    definition.creationBackground = {"test:valkyrie-background", std::nullopt};
    const std::array<mm8::AppearanceAssetInput, 4> assets = {{{"test:valkyrie-body", body}, {"test:valkyrie-portrait", portrait},
        {"test:valkyrie-bust", bust}, {"test:valkyrie-background", background}}};
    return {GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assets};
}

std::unique_ptr<MM8SessionResourceBundle> valkyrieBundle(bool withValkyrie, const mm8::AppearanceCatalog *look) {
    // Startup classes with Valkyrie built against `look`, or with no recruits at all.
    const auto &base = engine->_mm8SessionResources->view();
    mm8::CustomRecruitRules rules;
    rules.classForms = *base.classForms;
    if (look)
        rules.appearances = *look;
    const MM8ExtendedCharacterContext context{base.portraits, base.inventory, base.presentation, base.beacons};
    MemoryFileSystem files("valkyrie-fixture");
    const auto recruits = mm8::loadCustomRecruitCatalog(files, context, rules, withValkyrie ? mm8::valkyrieRecruit() : mm8::CustomRecruitBuiltins{});
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, base.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = base.additionalNpcDomains;
    inputs.classForms = base.classForms;
    inputs.customRecruits = withValkyrie ? &recruits : nullptr;
    inputs.appearances = look ? look : base.appearances;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

void restore(EngineController &game, const Blob &bytes) {
    bool completed = false;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        mm8::beginSessionRestore(bytes, engine->_mm8SessionResources->view());
        GameUI_LoadPlayerPortraitsAndVoices();
        DoPrepareWorld(true, 1);
        mm8::completeSessionRestore();
        completed = true;
    });
    for (int tick = 0; tick < 256 && !completed; ++tick)
        game.tick(); // The loading screen hands control back on every frame it draws.
    ASSERT_TRUE(completed);
}
} // namespace

GAME_TEST(MM8Valkyrie, OnlyTheRavenshoreInnOffersHerFromANewGame) {
    // Valkyrie waits at the Ravenshore Adventurer's Inn, which shares its house with the Dagger Wound Inn.
    const bool option = enabled();
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    EXPECT_EQ(valkyrieRoster().has_value(), option);
    for (std::string_view map : {"out01.odm", "out02.odm"}) {
        SCOPED_TRACE(map);
        if (map == "out02.odm")
            enterRavenshoreInn(game);
        else
            pack_test::enterOutdoorHouse(game, map, adventurersInn);
        EXPECT_EQ(valkyrieOffered(), option && map == "out02.odm");
        game.goToGame();
    }
}

GAME_TEST(MM8Valkyrie, HiringHerIsFreeAndBringsALevelFiveDragoon) {
    // Valkyrie's first hire is free, and she joins as a level 5 human Dragoon with Novice Spear, Air, Plate and Water.
    if (!enabled())
        return;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    pParty->SetGold(1000);
    auto gold = tapes.gold();
    auto party = tapes.custom([] { return static_cast<int>(pParty->pCharacters.size()); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(hireValkyrie(game));
    test.stopTaping();
    EXPECT_EQ(gold, tape(1000));
    EXPECT_EQ(party, tape(1, 2));
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(*valkyrieRoster()));
    const Character &valkyrie = pParty->pCharacters[1];
    EXPECT_EQ(valkyrie.name, "Valkyrie");
    EXPECT_EQ(mm8::characterClassIdentity(valkyrie), mm8::dragoonClass(false));
    EXPECT_EQ(localization->className(valkyrie), "Dragoon");
    EXPECT_EQ(valkyrie.uLevel, 5);
    EXPECT_EQ(valkyrie.GetRace(), RACE_HUMAN);
    EXPECT_EQ(valkyrie.uCurrentFace, 3);
    EXPECT_EQ(valkyrie.uVoiceID, 3);
    EXPECT_EQ(valkyrie.inventory.size(), 0);
    for (int native = 0; native < mm8::kSkillCount; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        const bool learned = skill == SKILL_SPEAR || skill == SKILL_AIR || skill == SKILL_PLATE || skill == SKILL_WATER;
        EXPECT_EQ(valkyrie.getSkillValue(skill), learned ? CombinedSkillValue::novice() : CombinedSkillValue::none()) << native;
    }
}

GAME_TEST(MM8Valkyrie, KnightPromotionRaisesHerSkillCeilingsToDragonKnight) {
    // A hired Valkyrie follows the native Knight promotion, which lifts her Lancer-level ceilings.
    if (!enabled())
        return;
    ASSERT_NO_FATAL_FAILURE(dt::create(game));
    ASSERT_NO_FATAL_FAILURE(hireValkyrie(game));
    const Character &valkyrie = pParty->pCharacters[1];
    const std::array skills = {SKILL_SPEAR, SKILL_ARMSMASTER, SKILL_AIR, SKILL_WATER, SKILL_PLATE, SKILL_AXE, SKILL_SHIELD, SKILL_SWORD,
                               SKILL_FIRE, SKILL_LIGHT};
    const std::array lancer = {MASTERY_MASTER, MASTERY_MASTER, MASTERY_EXPERT, MASTERY_EXPERT, MASTERY_EXPERT, MASTERY_EXPERT, MASTERY_EXPERT,
                               MASTERY_EXPERT, MASTERY_NONE, MASTERY_NONE};
    const std::array dragonKnight = {MASTERY_GRANDMASTER, MASTERY_GRANDMASTER, MASTERY_GRANDMASTER, MASTERY_GRANDMASTER,
                                     MASTERY_GRANDMASTER, MASTERY_MASTER, MASTERY_MASTER, MASTERY_EXPERT, MASTERY_NONE, MASTERY_EXPERT};
    for (size_t i = 0; i < skills.size(); ++i)
        EXPECT_EQ(valkyrie.maxSkillMastery(skills[i]), lancer[i]) << i;
    const auto experience = valkyrie.experience;
    ASSERT_NO_FATAL_FAILURE(dt::promoteNativeKnight(game));
    EXPECT_EQ(mm8::characterClassIdentity(valkyrie), mm8::dragoonClass(true));
    EXPECT_EQ(localization->className(valkyrie), "Dragon Knight");
    EXPECT_TRUE(valkyrie._achievedAwardsBits[promotionAward]);
    EXPECT_EQ(valkyrie.experience, experience + 50000);
    for (size_t i = 0; i < skills.size(); ++i)
        EXPECT_EQ(valkyrie.maxSkillMastery(skills[i]), dragonKnight[i]) << i;
}

GAME_TEST(MM8Valkyrie, PackArtDrawsHerAndMissingArtKeepsTheNativeBody) {
    // With an appearance pack Valkyrie draws its look, and without that art she keeps the native face 3 body.
    if (!enabled())
        return;
    const auto look = valkyrieLook();
    for (bool pack : {true, false}) {
        SCOPED_TRACE(pack);
        game.goToMainMenu();
        auto previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = valkyrieBundle(true, pack ? &look : nullptr);
        ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
        ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
        ASSERT_NO_FATAL_FAILURE(hireValkyrie(game));
        const Character &valkyrie = pParty->pCharacters[1];
        EXPECT_FALSE(valkyrie.mm8Appearance); // Nothing about the look is saved.
        GraphicsImage *portrait = registeredMM8Portrait(valkyrie, 0);
        EXPECT_EQ(portrait != nullptr, pack);
        if (portrait)
            EXPECT_EQ(portrait->rgba()[40][30], portraitColor);
        EXPECT_EQ(prepareMM8AppearancePaperdoll(valkyrie, false) != nullptr, pack);
    }
}

GAME_TEST(MM8Valkyrie, LoadingAnOlderCampaignAddsHerOnce) {
    // A campaign saved before the Dragoon option gains Valkyrie at Ravenshore when loaded, and loading it again adds no second copy.
    if (!enabled())
        return;
    game.goToMainMenu();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = valkyrieBundle(false, nullptr);
    ScopeGuard swap([&] { game.goToMainMenu(); if (previous) engine->_mm8SessionResources = std::move(previous); });
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_FALSE(valkyrieRoster());
    Blob older;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Older campaign", dates};
        serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &older);
    });
    ASSERT_FALSE(older.empty());
    auto fixture = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(previous);
    auto roster = tapes.custom([] { return static_cast<int>(pParty->pCharacters.rosterSize()); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(restore(game, older));
    ASSERT_NO_FATAL_FAILURE(restore(game, older));
    test.stopTaping();
    EXPECT_EQ(roster, tape(50, 51));
    EXPECT_EQ(valkyrieRoster(), std::optional<size_t>(50));
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(50));
    enterRavenshoreInn(game);
    EXPECT_TRUE(valkyrieOffered());
    EXPECT_FALSE(std::ranges::any_of(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id == "MM8Inn_ConfiguredRecruits";
    }));
}
