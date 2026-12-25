#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM6/MM6OutdoorFog.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Format.h"

#include "MM6MapEntranceForTest.h"

static void completeEditableMM6Party() {
    for (Character &character : pParty->pCharacters) {
        for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
            const Skill skill = character.GetSkillIdxByOrder(order);
            if (skill != SKILL_INVALID && !character.pActiveSkills[skill])
                character.pActiveSkills[skill] = CombinedSkillValue::novice();
        }
        if (character.GetSkillIdxByOrder(3) == SKILL_INVALID)
            throw std::runtime_error("MM6 creation party lacks four skills");
    }
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &character : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                character.IncreaseAttribute(stat);
    if (CharacterCreation_GetUnspentAttributePointCount() != 0)
        throw std::runtime_error("MM6 creation party could not spend attribute points");
}

static void enterFirstMapFromNewGame(EngineController &game) {
    // Default party through the creation screen, then the first map in the real game loop. The test-only new-game
    // callback seeds the map cache from the loaded archives and writes no save.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> chestOptIn;
    mm6::testing::setNewGameSaveOverride([] {
        auto firstMap = mm6::prepareNewGameMM6FromLoadedMaps();
        pMapDeltas.swap(firstMap.session.staged.worldAndVisuals.world.mapDeltas);
        mm6::chestTitleState() = firstMap.session.staged.worldAndVisuals.chestTitle;
    });
    game.runGameRoutine([&] { chestOptIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_PARTY_CREATION);
    game.runGameRoutine(completeEditableMM6Party);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    game.runGameRoutine([&] { chestOptIn.reset(); });
    mm6::testing::setNewGameSaveOverride({});
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void enterMapAtShippedEntrance(EngineController &game, std::string_view fileName) {
    // Loads the map at the first shipped MoveToMap that names it, or at its party start without one, the way the map
    // sweep does.
    const MapId map = pMapTable->GetMapInfo(fileName);
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(fileName);
    bool loaded = false;
    game.runGameRoutine([&] {
        for (Chest &chest : vChests)
            chest.position.reset(); // The first map's chest positions would make the target's chest load refuse.
        engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
        mm6::ScopedChestMapLoadOptIn chestOptIn;
        PrepareWorld(0);
        loaded = true;
    });
    while (!loaded)
        game.tick(); // The loading screen draws frames.
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

static Vec3f waterAhead() {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    for (int distance = 0; distance < 20000; distance += 32) {
        bool onWater = false;
        int faceId = -1;
        const Vec3f position = pParty->pos + ahead * distance;
        ODM_GetFloorLevel(position, &onWater, &faceId);
        if (onWater)
            return position;
    }
    throw std::runtime_error("No water ahead of the party");
}

static constexpr int SORCERER = 2;

static PlatformKey characterKey(int characterIndex) {
    return static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + characterIndex);
}

static void teachSorcerer(SpellId spell, CombinedSkillValue value) {
    Character &character = pParty->pCharacters[SORCERER];
    character.pActiveSkills[skillForSpell(spell)] = value;
    character.bHaveSpell[spell] = true;
    character.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(characterKey(SORCERER));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect or opens the target picker on the next frame.
}

static Pointi giveToBackpack(int characterIndex, ItemId item) {
    return pParty->pCharacters[characterIndex].inventory.add(Item(item)).geometry().topLeft();
}

static void drinkFromBackpack(EngineController &game, int characterIndex, Pointi cell) {
    // The character picks the potion up in the backpack and drops it on the paperdoll.
    game.pressAndReleaseKey(characterKey(characterIndex));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200}); // The paperdoll.
    game.tick();
}

static void talkToStreetNpc(EngineController &game, int actorId) {
    // Stand next to the street NPC, facing east towards her, and click on her.
    game.teleportTo(engine->_currentLoadedMapId, pActors[actorId].pos - Vec3f(150, 0, 0), 0);
    game.pointMouseAtActor(actorId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void clickNpcOption(EngineController &game, std::string_view label) {
    // Left click in the middle of the conversation topic with this label.
    ASSERT_NE(pDialogueWindow, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if (button->id.starts_with("NpcDialogue_Option") && button->label == label)
            center = button->rect.center();
    ASSERT_TRUE(center) << "No conversation topic " << label;
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

static void useHirelingAbility(EngineController &game) {
    // Click the first hireling's portrait, then the topic that uses the profession's ability.
    game.pressGuiButton("Game_Hireling1");
    game.tick();
    ASSERT_NE(pDialogueWindow, nullptr);
    std::optional<Pointi> center;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_USE_HIRED_NPC_ABILITY))
            center = button->rect.center();
    ASSERT_TRUE(center) << "The hireling offers no ability";
    game.pressAndReleaseButton(BUTTON_LEFT, *center);
    game.tick();
}

static int portraitUnder(const DrawnQuad &quad) {
    return quad.position.x / 113;
}

static std::vector<bool> portraitsWith(const AccessibleVector<DrawnQuad> &quads, std::string_view texturePrefix) {
    std::vector<bool> result(4, false);
    for (const DrawnQuad &quad : quads)
        if (quad.position.y >= 371 && quad.texture.starts_with(texturePrefix))
            result[portraitUnder(quad)] = true;
    return result;
}

GAME_TEST(MM6PortraitOverlays, BlessSparklesAndIcon) {
    // Bless drew no sparkle over the portraits it blessed and no Bless icon on them.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        SCOPED_TRACE(fmt::format("mastery={}", std::to_underlying(mastery)));
        test.prepareForNextTest();
        auto quadsTape = tapes.hudQuads();
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_BLESS, CombinedSkillValue(4, mastery));
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_BLESS);
        if (mastery == MASTERY_NOVICE) {
            game.pressAndReleaseKey(characterKey(0)); // Novice Bless asks for its target.
            game.tick(2); // The picked target queues the cast for the next frame.
        }
        game.tick(8); // The sparkle plays out.

        const std::vector<bool> blessed = mastery == MASTERY_NOVICE ? std::vector{true, false, false, false} : std::vector{true, true, true, true};
        EXPECT_EQ(portraitsWith(quadsTape.flatten(), "spark03"), blessed);
        EXPECT_EQ(portraitsWith(quadsTape.back(), "spark03"), std::vector(4, false));
        EXPECT_EQ(portraitsWith(quadsTape.back(), "c1_bless"), blessed);
    }
}

GAME_TEST(MM6PortraitOverlays, BuffPotionSparkles) {
    // A Bless potion drew no sparkle over the drinker's portrait and no Bless icon on it.
    auto quadsTape = tapes.hudQuads();
    enterFirstMapFromNewGame(game);
    const Pointi potion = giveToBackpack(1, static_cast<ItemId>(177));
    test.startTaping();

    drinkFromBackpack(game, 1, potion);
    game.tick(9); // The character screen closes, then the sparkle plays out.

    EXPECT_EQ(portraitsWith(quadsTape.flatten(), "spark03"), std::vector({false, true, false, false}));
    EXPECT_EQ(portraitsWith(quadsTape.back(), "spark03"), std::vector(4, false));
    EXPECT_EQ(portraitsWith(quadsTape.back(), "c1_bless"), std::vector({false, true, false, false}));
}

GAME_TEST(MM6PortraitOverlays, HirelingBlessSparkles) {
    // A hired Acolyte's Bless drew no sparkle over the portraits and no Bless icon on them.
    auto quadsTape = tapes.hudQuads();
    enterFirstMapFromNewGame(game);
    game.runGameRoutine([] { pParty->SetGold(10000, true); });
    talkToStreetNpc(game, 4); // Dal the Acolyte.
    clickNpcOption(game, "Join");
    clickNpcOption(game, "Hire");
    pParty->pHirelings[0].profession = NPC_PROFESSION_CHAPLAIN; // MM6's Acolyte, who blesses.
    test.startTaping();

    useHirelingAbility(game);
    game.tick(9); // The conversation closes, then the sparkle plays out.

    EXPECT_EQ(portraitsWith(quadsTape.flatten(), "spark03"), std::vector(4, true));
    EXPECT_EQ(portraitsWith(quadsTape.back(), "spark03"), std::vector(4, false));
    EXPECT_EQ(portraitsWith(quadsTape.back(), "c1_bless"), std::vector(4, true));
}

GAME_TEST(MM6PortraitOverlays, EveryPartyBuffShowsItsIcon) {
    // Every party buff spell shows its icon, on the shelf, around the portraits or in the view.
    auto quadsTape = tapes.hudQuads();
    enterFirstMapFromNewGame(game);
    struct Buff {
        SpellId spell;
        std::vector<DrawnQuad> icons;
    };
    const std::vector<Buff> buffs = {
        {static_cast<SpellId>(3), {{"i2_fire", {513, 231}}}}, // Protection from Fire.
        {static_cast<SpellId>(14), {{"i3_ltng", {530, 231}}}}, // Protection from Electricity.
        {static_cast<SpellId>(25), {{"i4_cold", {555, 231}}}}, // Protection from Cold.
        {mm6::SPELL_PROTECTION_FROM_MAGIC, {{"i6_magc", {597, 231}}}},
        {static_cast<SpellId>(69), {{"i5_pois", {579, 231}}}}, // Protection from Poison.
        {mm6::SPELL_FEATHER_FALL, {{"i1_ffal", {490, 231}}}},
        {static_cast<SpellId>(12), {{"wizeye", {547, 20}}}}, // Wizard Eye.
        {mm6::SPELL_BLESS, {{"c1_bless", {13, 449}}, {"c1_bless", {126, 449}}, {"c1_bless", {239, 449}}, {"c1_bless", {351, 449}}}},
        {mm6::SPELL_HEROISM, {{"c2_hero", {22, 461}}, {"c2_hero", {135, 461}}, {"c2_hero", {248, 461}}, {"c2_hero", {360, 461}}}},
        {mm6::SPELL_HASTE, {{"c3_haste", {41, 469}}, {"c3_haste", {154, 469}}, {"c3_haste", {267, 469}}, {"c3_haste", {379, 469}}}},
        {mm6::SPELL_SHIELD, {{"c4_shild", {61, 460}}, {"c4_shild", {174, 460}}, {"c4_shild", {287, 460}}, {"c4_shild", {399, 460}}}},
        {mm6::SPELL_STONE_SKIN, {{"c5_sskin", {77, 464}}, {"c5_sskin", {190, 464}}, {"c5_sskin", {303, 464}}, {"c5_sskin", {415, 464}}}},
        {mm6::SPELL_FLY, {{"fly", {431, 2}}}},
        {mm6::SPELL_WATER_WALK, {{"watwalk", {11, 310}}}},
        {mm6::SPELL_GUARDIAN_ANGEL, {{"guardang", {0, -8}}}},
    };
    const auto iconOrder = [](const DrawnQuad &quad) { return std::tuple(quad.texture, quad.position.x, quad.position.y); };
    for (const Buff &buff : buffs)
        teachSorcerer(buff.spell, CombinedSkillValue(10, MASTERY_MASTER));
    pParty->pCharacters[SORCERER].mana = 10000;
    test.startTaping();

    for (const Buff &buff : buffs) {
        castFromSpellbook(game, buff.spell);
        for (int frame = 0; frame < 1000 && pParty->pCharacters[SORCERER].timeToRecovery > 0_ticks; frame++)
            game.tick();
    }

    auto withoutBook = quadsTape.filter([](const AccessibleVector<DrawnQuad> &quads) {
        return !quads.contains([](const DrawnQuad &quad) { return quad.texture == "book"; }); // The spellbook hides the view icons.
    });
    auto icons = withoutBook.map([&](const AccessibleVector<DrawnQuad> &quads) {
        std::vector<DrawnQuad> result;
        for (DrawnQuad quad : quads) {
            while (!quad.texture.empty() && std::isdigit(static_cast<unsigned char>(quad.texture.back())))
                quad.texture.pop_back(); // Animation frames are numbered, fly1 and on.
            for (const Buff &buff : buffs)
                if (std::ranges::contains(buff.icons, quad))
                    result.push_back(quad);
        }
        std::ranges::sort(result, {}, iconOrder);
        return AccessibleVector<DrawnQuad>(result.begin(), result.end());
    });
    AccessibleVector<AccessibleVector<DrawnQuad>> expected = {{}};
    std::vector<DrawnQuad> lit;
    for (const Buff &buff : buffs) {
        lit.insert(lit.end(), buff.icons.begin(), buff.icons.end());
        std::ranges::sort(lit, {}, iconOrder);
        expected.push_back(AccessibleVector<DrawnQuad>(lit.begin(), lit.end()));
    }
    EXPECT_EQ(icons.unique(), expected);
}

GAME_TEST(MM6ViewOverlays, FlyIcon) {
    // Fly showed no icon in the 3D view. MM6 shows the wings in its top right corner and flaps them only in flight.
    auto quadsTape = tapes.hudQuads();
    auto flyingTape = tapes.custom([] { return pParty->bFlying; });
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_FLY, CombinedSkillValue(4, MASTERY_NOVICE));
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_FLY);
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(10); // The party rises clear of the ground.
    game.releaseKey(PlatformKey::KEY_PAGEUP);

    EXPECT_EQ(flyingTape, tape(false, true));
    const AccessibleVector<DrawnQuad> icons = quadsTape.flatten().filter([](const DrawnQuad &quad) { return quad.texture.starts_with("fly"); });
    ASSERT_FALSE(icons.empty());
    EXPECT_EQ(icons.front(), DrawnQuad("fly1", {431, 2})); // Still before the party takes off.
    EXPECT_EQ(icons.map([](const DrawnQuad &quad) { return quad.position; }).unique(), tape(Pointi(431, 2)));
    EXPECT_GT(icons.map([](const DrawnQuad &quad) { return quad.texture; }).unique().size(), 1);
}

GAME_TEST(MM6ViewOverlays, WaterWalkIcon) {
    // Water Walk showed no icon in the 3D view. MM6 shows it in the bottom left corner and animates it on water.
    auto quadsTape = tapes.hudQuads();
    auto onWaterTape = tapes.custom([] { return static_cast<bool>(pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER); });
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_WATER_WALK, CombinedSkillValue(4, MASTERY_MASTER));
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_WATER_WALK);
    game.runGameRoutine([] { pParty->pos = waterAhead(); });
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(6); // The party drops from shore height to the water and walks out over it.
    game.releaseKey(PlatformKey::KEY_UP);

    EXPECT_EQ(onWaterTape, tape(false, true));
    const AccessibleVector<DrawnQuad> icons = quadsTape.flatten().filter([](const DrawnQuad &quad) { return quad.texture.starts_with("watwalk"); });
    ASSERT_FALSE(icons.empty());
    EXPECT_EQ(icons.front(), DrawnQuad("watwalk1", {11, 310})); // Still on the shore.
    EXPECT_EQ(icons.map([](const DrawnQuad &quad) { return quad.position; }).unique(), tape(Pointi(11, 310)));
    EXPECT_GT(icons.map([](const DrawnQuad &quad) { return quad.texture; }).unique().size(), 1);
}

GAME_TEST(MM6ViewOverlays, TorchLightRadius) {
    // Torch Light lit 800 units a point of power indoors, MM6 lights 1024.
    auto radiusTape = tapes.custom([] { return pParty->TorchLightLastIntensity; });
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d02.blv");
    teachSorcerer(SPELL_FIRE_TORCH_LIGHT, CombinedSkillValue(4, MASTERY_MASTER));
    test.startTaping();

    castFromSpellbook(game, SPELL_FIRE_TORCH_LIGHT);

    EXPECT_EQ(radiusTape, tape(1024.0f, 4096.0f));
}

GAME_TEST(MM6Fog, NewDayRollsTheFog) {
    // The MM6 port drew no fog. A new day rolls it from MM6.exe's chances for the map, which always give outc3 fog, and the
    // map's visit block keeps it.
    auto foggyTape = tapes.custom([] { return static_cast<bool>(pOutdoor->weather.flags & MAP_WEATHER_FOGGY); });
    auto storedTape = tapes.custom([] { return mm6::mapVisitFog(pOutdoor->mm6DeltaBytes).foggy; });
    auto distanceTape = tapes.custom([] { return std::pair(pOutdoor->weather.fogWeakDistance, pOutdoor->weather.fogStrongDistance); });
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "outc3.odm");
    for (Actor &actor : pActors)
        actor.aiState = Removed; // The monsters around the entrance would keep the party from resting.
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    while (currentRestType != REST_NONE)
        game.tick(); // The hours pass until dawn.

    EXPECT_EQ(foggyTape, tape(false, true));
    EXPECT_EQ(storedTape, tape(false, true));
    EXPECT_EQ(distanceTape.back(), std::pair(0, 4096)); // Medium fog.
}


GAME_TEST(MM6Trails, FireBoltLeavesRedDots) {
    // A Fire Bolt's trail was drawn with MM7's effpar03 bitmap, which MM6 lacks, so it showed missing-texture boxes. MM6
    // leaves dots of the object's trail colour.
    auto trailTape = tapes.custom([] {
        std::vector<std::pair<bool, Color>> result;
        for (const Particle &particle : engine->particle_engine->pParticles)
            if (particle.timeToLive > 0_ticks)
                result.emplace_back(particle.texture == assets->getMM6ParticleDot(), particle.uParticleColor);
        std::ranges::sort(result, [](const auto &l, const auto &r) { return l.first < r.first; });
        result.erase(std::unique(result.begin(), result.end()), result.end());
        return result;
    });
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_FIRE_BOLT, CombinedSkillValue(4, MASTERY_NOVICE));
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_FIRE_BOLT);
    game.tick(); // The bolt flies a frame and leaves its first dots.

    EXPECT_EQ(trailTape.back(), std::vector({std::pair(true, Color(255, 0, 0))}));
}

GAME_TEST(MM6ViewOverlays, HitMonsterSplashes) {
    // A monster hit by a spell showed no splash, MM6 draws the blood splash over it, sized by the damage.
    auto quadsTape = tapes.hudQuads();
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_FIRE_BOLT, CombinedSkillValue(10, MASTERY_NOVICE));
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int monster = game.spawnMonster(pParty->pos + ahead * 1000, static_cast<MonsterId>(1), SPAWN_DUMMY)->id;
    auto hpTape = actorTapes.hp(monster);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_FIRE_BOLT);
    for (int frame = 0; frame < 20 && hpTape.size() == 1; frame++)
        game.tick(); // The bolt flies to the monster.

    ASSERT_EQ(hpTape.size(), 2);
    const AccessibleVector<DrawnQuad> splashes = quadsTape.flatten().filter([](const DrawnQuad &quad) { return quad.texture.starts_with("splat01"); });
    ASSERT_FALSE(splashes.empty());
    EXPECT_EQ(splashes.front().texture, "splat01a");
    for (const DrawnQuad &splash : splashes)
        EXPECT_TRUE(pViewport.contains(splash.position)) << splash.position.x << "," << splash.position.y;
}

GAME_TEST(MM6Chest, CancelButtonBackgroundIsMM6Art) {
    // The shared cancel button background was MM7's ib-bcu-a, which MM6's icons.lod lacks, so loading it logged a
    // missing icon.
    enterFirstMapFromNewGame(game);

    ASSERT_NE(ui_exit_cancel_button_background, nullptr);
    EXPECT_EQ(ui_exit_cancel_button_background->name(), "buttesc1");
    EXPECT_GT(engine->resources()->iconSize(ui_exit_cancel_button_background->name()).w, 0);
}
