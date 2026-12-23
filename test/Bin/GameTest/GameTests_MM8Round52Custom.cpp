#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8LichPromotionTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8AppearanceCatalog.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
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
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIStatusBar.h"
#include "Io/KeyboardActionMapping.h"
#include "Io/Mouse.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Image/Image.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

static constexpr HouseId recruitInn = static_cast<HouseId>(185); // MM8 opens this Inn from both Dagger Wound and Ravenshore.
static constexpr std::string_view recruitInstance = "test.round52:recruit";
static constexpr std::string_view recruitName = "Round Recruit";
static constexpr std::string_view lookId = "test:round52-look";
static constexpr std::string_view modelId = "test:round52-model";
static const Color portraitColor(180, 40, 200);

static int recruitFace(Class cls) {
    // The first native face of the class's family.
    const auto &rules = mm8::portraitRules();
    const int native = *mm8::nativeClass(cls);
    for (int face = 0; face < static_cast<int>(rules.nativeClasses.size()); ++face)
        if (rules.nativeClasses[face] / 2 == native / 2)
            return face;
    throw Exception("MM8 has no native face for the test recruit's class");
}

static int otherSexVoice(int face) {
    // The first voice of the other sex.
    const auto &sexes = mm8::portraitRules().sexes;
    for (int voice = 0; voice < mm8::kClassFaceCount; ++voice)
        if (sexes[voice] != sexes[face] && (sexes[voice] == SEX_MALE || sexes[voice] == SEX_FEMALE))
            return voice;
    throw Exception("MM8 has no voice of the other sex");
}

static Color frameColor(int frame) {
    return Color(8 + 4 * frame, 200, 60);
}

static mm8::AppearanceCatalog recruitLook(int face, bool framesDiffer) {
    // A registered look on native face `face`. With `framesDiffer` every portrait frame slot has its own colour.
    const mm8::AppearanceModelRef modelRef{std::string(modelId), 1};
    const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, modelRef, face, *pItemTable);
    std::vector<RgbaImage> images;
    std::vector<std::string> ids;
    images.push_back(RgbaImage::solid(Color(90, 90, 160), 40, 120));
    ids.push_back("test:round52-body");
    images.push_back(RgbaImage::solid(Color(60, 70, 80), 63, 73));
    ids.push_back("test:round52-bust");
    images.push_back(RgbaImage::solid(Color(10, 20, 30), 172, 378));
    ids.push_back("test:round52-background");
    mm8::AppearanceModelDefinition model{modelRef, {173, 378}, {}, {}};
    for (const auto &pose : contract.poses)
        model.poses.push_back({pose, {{{"test:round52-body", std::nullopt}, {60, 100}}}});
    for (const auto &key : contract.equipment) {
        if (std::ranges::contains(contract.mayHide, key))
            model.equipment.push_back({key, {}, std::nullopt, true});
        else
            model.equipment.push_back({key, {}, Recti(12, 40, 24, 24)});
    }
    mm8::AppearanceDefinition definition;
    definition.identity = {face, mm8::AppearanceRef{std::string(lookId), 1}};
    definition.name = "Round 52 look";
    definition.model = modelRef;
    for (int frame = 0; frame < 56; ++frame) {
        const std::string id = framesDiffer ? fmt::format("test:round52-portrait-{}", frame) : "test:round52-portrait";
        definition.portraits[frame] = {id, std::nullopt};
        if (framesDiffer || frame == 0) {
            images.push_back(RgbaImage::solid(framesDiffer ? frameColor(frame) : portraitColor, 59, 79));
            ids.push_back(id);
        }
    }
    definition.innBust = {"test:round52-bust", std::nullopt};
    definition.creationBackground = {"test:round52-background", std::nullopt};
    std::vector<mm8::AppearanceAssetInput> assets;
    for (size_t i = 0; i < images.size(); ++i)
        assets.push_back({ids[i], images[i]});
    return {GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assets};
}

static std::string recruitManifest(Class cls, int face, int voice, bool namesLook) {
    // A recruits.json with one recruit, which may name the registered look.
    const std::string appearance = namesLook ? fmt::format(R"(,"appearance":{{"id":"{}","version":1}})", lookId) : "";
    return fmt::format(R"({{"version":1,"game":"mm8","definitions":[{{"id":"test.round52:definition","version":1,"name":"{}",)"
        R"("nativeClass":{},"portrait":{},"voice":{},"equipment":"none"{}}}],)"
        R"("instances":[{{"id":"{}","definition":"test.round52:definition","version":1}}]}})",
        recruitName, *mm8::nativeClass(cls), face, voice, appearance, recruitInstance);
}

static std::unique_ptr<MM8SessionResourceBundle> recruitProvider(const std::string &manifest, const mm8::AppearanceCatalog *look) {
    // Startup resources reading `manifest` as recruits.json, with `look` as the selected appearance pack.
    const auto &base = engine->_mm8SessionResources->view();
    mm8::CustomRecruitRules rules;
    rules.classForms = *base.classForms;
    if (look)
        rules.appearances = *look;
    MemoryFileSystem files("round52-custom-recruits");
    files.write(mm8::customRecruitManifestPath, Blob::fromString(manifest));
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, base.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = base.additionalNpcDomains;
    inputs.classForms = base.classForms;
    inputs.appearances = look ? look : base.appearances;
    return loadMM8SessionResourceBundle(GameTitle::MM8, inputs, files, rules, {});
}

static std::optional<size_t> recruitRoster() {
    return pParty->pCharacters.mm8RosterForInstance(recruitInstance);
}

static std::vector<size_t> partyOrder() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

static void startOnTheIsland(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static void enterRecruitInn(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", recruitInn));
}

static void hire(EngineController &game, std::string_view name) {
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, name));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
}

static void dismissSelected(EngineController &game) {
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
}

static std::string portraitStem(int face) {
    return ascii::toLower(mm8::portraitRules().stems.at(face));
}

static std::string portraitPicture(int face, int picture) {
    return fmt::format("{}{:02}", portraitStem(face), picture);
}

static std::optional<std::string> slotPortrait(const std::vector<DrawnQuad> &frame, int slot) {
    // Texture the HUD drew at a party slot's portrait. Registered art draws without a texture name.
    const auto quad = std::ranges::find(frame, mm8HudPortraitPosition(slot), &DrawnQuad::position);
    if (quad == frame.end())
        return std::nullopt;
    return quad->texture;
}

static std::map<PortraitId, std::set<int>> portraitMoods() {
    // Every expression the portrait frame table animates, with the picture numbers each of its frames shows.
    std::map<PortraitId, std::set<int>> result;
    const auto &frames = pPortraitFrameTable->pFrames;
    for (size_t i = 0; i < frames.size(); ++i) {
        const PortraitId portrait = frames[i].portrait;
        if (portrait == PORTRAIT_INVALID || result.contains(portrait))
            continue;
        std::set<int> pictures = {frames[i].textureIndex};
        for (size_t j = i; j + 1 < frames.size() && (frames[j].flags & FRAME_HAS_MORE); ++j)
            pictures.insert(frames[j + 1].textureIndex);
        result.emplace(portrait, std::move(pictures));
    }
    return result;
}

static int speechVoice(SoundId sound) {
    // Voice of a character speech sound, which the engine numbers 4998 + 2 * (variant + 50 * voice) + subvariant.
    const int id = std::to_underlying(sound);
    return id >= 4998 && id < 4998 + 100 * mm8::kClassFaceCount ? (id - 4998) / 100 : -1;
}

static void reloadCapturedSession(EngineController &game) {
    // Encodes the running session as a save does, then restores those bytes as loading that save does.
    Blob bytes;
    game.runGameRoutine([&] {
        gameTimer->setPaused(true);
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, "Reload", dates};
        serialize(captureMM8FreshSession(source, engine->_mm8SessionResources->view()), &bytes);
    });
    ASSERT_FALSE(bytes.empty());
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

static void clickInnDoor(EngineController &game) {
    // Clicks the Dagger Wound Inn door the party stands in front of, without leaving the map.
    for (size_t face = 0; face < pOutdoor->faces.size(); ++face) {
        const auto &surface = pOutdoor->faces[face];
        if (!surface.Clickable() || !engine->_localEventMap.isInteractive(surface.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(surface.eventId), [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == recruitInn;
            }))
            continue;
        try {
            game.pointMouseAtFace(face);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
        } catch (const Exception &) {
            continue;
        }
        if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == recruitInn)
            return;
    }
    FAIL() << "No visible Inn door accepts the click";
}

static void recover(EngineController &game, size_t roster) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters.rosterAt(roster).timeToRecovery; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(roster).timeToRecovery, 0_ticks);
}

static constexpr std::array<size_t, 4> reorderBefore = {0, 1, 2, 7};
static constexpr std::array<size_t, 3> reorderAfter = {0, 2, 7};
static constexpr std::array<size_t, 4> reorderAfterRehire = {0, 2, 7, 1};

static void prepareReorderAtInn(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    for (Actor &actor : pActors)
        actor.aiState = Disabled;
    pack_test::setOrder(reorderBefore, 0);
    for (Character &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
    }
    ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
    game.goToGame();
}

static void bindReorderEvent() {
    // The door runs a test EVT program that dismisses the second member without selecting them.
    const Pid door = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;
    ASSERT_EQ(door.type(), OBJECT_Face);
    auto &face = pOutdoor->faces.at(door.id());
    ASSERT_TRUE(face.Clickable());
    ASSERT_TRUE(engine->_localEventMap.isInteractive(face.eventId));
    constexpr int event = 60000;
    ASSERT_FALSE(engine->_localEventMap.hasEvent(event));
    EvtInstruction dismiss(EVENT_Subtract);
    dismiss.gameTitle = GameTitle::MM8;
    dismiss.data.variable_descr.type = VAR_MM8_Players;
    dismiss.data.variable_descr.value = 1;
    engine->_localEventMap.add(event, dismiss);
    EvtInstruction end(EVENT_Exit);
    end.gameTitle = GameTitle::MM8;
    end.step = 1;
    engine->_localEventMap.add(event, end);
    face.eventId = event;
}

static void pressReorderEvent(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(partyOrder(), std::vector<size_t>(reorderAfter.begin(), reorderAfter.end()));
}

static void dismissMemberAhead(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressGuiButton("Game_Character2");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(dismissSelected(game));
    ASSERT_EQ(partyOrder(), std::vector<size_t>(reorderAfter.begin(), reorderAfter.end()));
}

static void rehireMemberAtEnd(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(hire(game, pParty->pCharacters.rosterAt(1).name));
    ASSERT_EQ(partyOrder(), std::vector<size_t>(reorderAfterRehire.begin(), reorderAfterRehire.end()));
}

static void teachReorderSpell(size_t roster, Class bodyClass, Skill skill, Mastery mastery, SpellId spell, int rank) {
    auto &body = pParty->pCharacters.rosterAt(roster);
    body.classType = bodyClass;
    body.setSkillValue(skill, CombinedSkillValue(rank, mastery));
    body.setSpellKnown(spell);
    body.mana = 100;
}

GAME_TEST(MM8CustomReorder, PendingFirstAidChargesItsOriginalCasterAfterSlotCompaction) {
    // A pending First Aid keeps its caster while the target picker is open.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    ASSERT_NO_FATAL_FAILURE(bindReorderEvent());
    for (size_t roster : {2, 7})
        teachReorderSpell(roster, CLASS_MM8_CLERIC, SKILL_BODY, MASTERY_NOVICE, SPELL_BODY_FIRST_AID, 5);
    pParty->pCharacters.rosterAt(0).health = 1;
    auto order = tapes.custom(&partyOrder);
    auto patient = tapes.custom([] { return pParty->pCharacters.rosterAt(0).health; });
    auto mana = tapes.custom([] {
        return std::array{pParty->pCharacters.rosterAt(2).mana, pParty->pCharacters.rosterAt(7).mana};
    });
    auto pending = tapes.custom(&CastSpellInfoHelpers::hasPendingSpellCastForSave);
    test.startTaping();
    game.tick();
    game.castSpell(2, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_TRUE(pGUIWindow_CastTargetedSpell);
    ASSERT_TRUE(pending.back());
    ASSERT_NO_FATAL_FAILURE(pressReorderEvent(game));
    ASSERT_TRUE(pending.back());
    ASSERT_TRUE(pGUIWindow_CastTargetedSpell);
    EXPECT_EQ(patient, tape(1));
    game.pressGuiButton("CastSpell_Character1");
    game.tick();
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 1, 2, 7}, std::vector<size_t>{0, 2, 7}));
    EXPECT_EQ(pending, tape(false, true, false));
    EXPECT_EQ(patient, tape(1, 16));
    const int cost = pSpellDatas[SPELL_BODY_FIRST_AID].mana_per_skill[MASTERY_NOVICE];
    EXPECT_EQ(mana, tape(std::array{100, 100}, std::array{100 - cost, 100}));
}

GAME_TEST(MM8CustomReorder, ElementalCountsAgainstItsSummonerAfterSlotCompaction) {
    // An Expert's existing Elemental still occupies that member's only summon slot after an Inn dismissal.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    teachReorderSpell(2, CLASS_MM8_PRIEST_OF_LIGHT, SKILL_LIGHT, MASTERY_EXPERT, SPELL_LIGHT_SUMMON_ELEMENTAL, 10);
    auto summoners = tapes.custom([] {
        std::vector<Pid> result;
        for (const Actor &actor : pActors)
            if (actor.summonerId.type() == OBJECT_Character && actor.aiState != Disabled && actor.aiState != Removed && actor.aiState != Dead)
                result.push_back(actor.summonerId);
        return result;
    });
    auto status = tapes.statusBar();
    auto mana = tapes.custom([] { return pParty->pCharacters.rosterAt(2).mana; });
    test.startTaping();
    game.tick();
    game.castSpell(2, SPELL_LIGHT_SUMMON_ELEMENTAL);
    game.tick();
    ASSERT_EQ(summoners, tape(std::vector<Pid>{}, std::vector{Pid(OBJECT_Character, 2)}));
    ASSERT_NO_FATAL_FAILURE(recover(game, 2));
    ASSERT_NO_FATAL_FAILURE(clickInnDoor(game));
    ASSERT_NO_FATAL_FAILURE(dismissMemberAhead(game));
    ASSERT_NO_FATAL_FAILURE(rehireMemberAtEnd(game));
    game.goToGame();
    game.castSpell(1, SPELL_LIGHT_SUMMON_ELEMENTAL);
    game.tick();
    EXPECT_EQ(summoners, tape(std::vector<Pid>{}, std::vector{Pid(OBJECT_Character, 2)}));
    EXPECT_CONTAINS(status, localization->str(LSTR_THIS_CHARACTER_CANT_SUMMON_ANY_MORE));
    const int cost = pSpellDatas[SPELL_LIGHT_SUMMON_ELEMENTAL].mana_per_skill[MASTERY_EXPERT];
    EXPECT_EQ(mana, tape(100, 100 - cost));
}

GAME_TEST(MM8CustomReorder, LifedrainHealsTheMemberWhoFiredBeforeSlotCompaction) {
    // A bolt already in flight heals its Vampire even after another member takes the firing slot.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    teachReorderSpell(2, CLASS_MM8_VAMPIRE, SKILL_VAMPIRE_ABILITY, MASTERY_NOVICE, SPELL_VAMPIRE_LIFEDRAIN, 1);
    pParty->pCharacters.rosterAt(2).health = 1;
    pParty->pCharacters.rosterAt(7).health = 1;
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f door = pParty->pos;
    const int yaw = pParty->_viewYaw * 360 / 2048;
    const int pitch = pParty->_viewPitch * 360 / 2048;
    game.teleportTo(map, door, yaw + 180, 0);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 1800, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    auto targetHealth = actorTapes.hp(target);
    auto partyHealth = tapes.custom([] {
        return std::array{pParty->pCharacters.rosterAt(2).health, pParty->pCharacters.rosterAt(7).health};
    });
    auto bolts = tapes.custom([] {
        return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.uSpellID == SPELL_VAMPIRE_LIFEDRAIN && sprite.spell_caster_pid == Pid(OBJECT_Character, 2);
        });
    });
    test.startTaping();
    game.tick();
    game.castSpell(2, SPELL_VAMPIRE_LIFEDRAIN);
    game.tick();
    ASSERT_TRUE(pGUIWindow_CastTargetedSpell);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(bolts.back(), 1);
    ASSERT_EQ(targetHealth.size(), 1);
    game.teleportTo(map, door, yaw, pitch);
    ASSERT_NO_FATAL_FAILURE(clickInnDoor(game));
    ASSERT_NO_FATAL_FAILURE(dismissMemberAhead(game));
    ASSERT_EQ(bolts.back(), 1);
    ASSERT_EQ(targetHealth.size(), 1);
    game.goToGame();
    for (int frame = 0; frame < 60 && targetHealth.size() == 1; ++frame)
        game.tick();
    const int damage = -targetHealth.delta();
    ASSERT_GE(damage, 3);
    EXPECT_EQ(partyHealth, tape(std::array{1, 1}, std::array{1 + damage / 3, 1}));
}

GAME_TEST(MM8CustomReorder, PersonalBlessAndItsEffectFollowTheRecipientAfterSlotCompaction) {
    // The living buff, its owner and its portrait effect move together when the party closes up.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    ASSERT_NO_FATAL_FAILURE(bindReorderEvent());
    teachReorderSpell(0, CLASS_MM8_CLERIC, SKILL_SPIRIT, MASTERY_NOVICE, SPELL_SPIRIT_BLESS, 5);
    EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs.fill({});
    auto owners = tapes.custom([] {
        std::vector<size_t> result;
        for (size_t roster : reorderBefore)
            if (pParty->pCharacters.rosterAt(roster).pCharacterBuffs[CHARACTER_BUFF_BLESS].Active())
                result.push_back(roster);
        return result;
    });
    auto effects = tapes.custom([] {
        std::vector<int> result;
        const auto &animations = EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs;
        for (int slot = 0; slot < std::ssize(animations); ++slot)
            if (animations[slot].bRender)
                result.push_back(slot);
        return result;
    });
    auto hud = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_SPIRIT_BLESS);
    game.tick();
    game.pressGuiButton("CastSpell_Character3");
    game.tick();
    ASSERT_EQ(owners, tape(std::vector<size_t>{}, std::vector<size_t>{2}));
    ASSERT_EQ(effects.back(), (std::vector{2}));
    ASSERT_NO_FATAL_FAILURE(pressReorderEvent(game));
    EXPECT_EQ(owners, tape(std::vector<size_t>{}, std::vector<size_t>{2}));
    EXPECT_EQ(effects, tape(std::vector<int>{}, std::vector{2}, std::vector{1}));
    ASSERT_GT(hud.size(), 0);
    std::vector<Pointi> markers;
    for (const DrawnQuad &quad : hud.back())
        if (quad.texture == mm8HudBuffMarker)
            markers.push_back(quad.position);
    EXPECT_EQ(markers, (std::vector{mm8HudBuffMarkerPosition(1)}));
}

GAME_TEST(MM8CustomReorder, SelectedSurvivorKeepsTheSelectionRingAfterSlotCompaction) {
    // Removing a different member through an event preserves the selected survivor and moves her ring.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    ASSERT_NO_FATAL_FAILURE(bindReorderEvent());
    auto selected = tapes.custom([] {
        return pParty->hasActiveCharacter() ? static_cast<int>(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())) : -1;
    });
    auto hud = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    ASSERT_EQ(selected.back(), 2);
    ASSERT_NO_FATAL_FAILURE(pressReorderEvent(game));
    EXPECT_EQ(selected, tape(0, 2));
    ASSERT_GT(hud.size(), 0);
    const auto ring = std::ranges::find(hud.back(), mm8HudSelectionRing, &DrawnQuad::texture);
    ASSERT_NE(ring, hud.back().end());
    EXPECT_EQ(ring->position, mm8HudPortraitPosition(1));
}

GAME_TEST(MM8CustomReorder, NativePortraitCacheReloadsTheMembersWhoChangeSlots) {
    // The old and new occupied slots draw their new faces immediately after the Inn closes up the party.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    for (size_t slot = 1; slot < reorderBefore.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.uCurrentFace = slot * 2;
        GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
    }
    ASSERT_NO_FATAL_FAILURE(clickInnDoor(game));
    auto hud = tapes.hudQuads();
    test.startTaping();
    game.tick();
    ASSERT_GT(hud.size(), 0);
    ASSERT_TRUE(slotPortrait(hud.back(), 1).value_or("").starts_with(portraitStem(2)));
    ASSERT_TRUE(slotPortrait(hud.back(), 2).value_or("").starts_with(portraitStem(4)));
    ASSERT_TRUE(slotPortrait(hud.back(), 3).value_or("").starts_with(portraitStem(6)));
    ASSERT_NO_FATAL_FAILURE(dismissMemberAhead(game));
    EXPECT_TRUE(slotPortrait(hud.back(), 1).value_or("").starts_with(portraitStem(4)));
    EXPECT_TRUE(slotPortrait(hud.back(), 2).value_or("").starts_with(portraitStem(6)));
    EXPECT_FALSE(slotPortrait(hud.back(), 3).has_value());
}

GAME_TEST(MM8CustomReorder, LloydsBeaconRetainsItsOwnerAndRecallsAfterSlotCompaction) {
    // A member recalls their own marked location after changing slots.
    ASSERT_NO_FATAL_FAILURE(prepareReorderAtInn(game));
    teachReorderSpell(2, CLASS_MM8_LICH, SKILL_WATER, MASTERY_GRANDMASTER, SPELL_WATER_LLOYDS_BEACON, 10);
    const MapId map = engine->_currentLoadedMapId;
    const Vec3f door = pParty->pos;
    const int yaw = pParty->_viewYaw * 360 / 2048;
    const int pitch = pParty->_viewPitch * 360 / 2048;
    const Vec3f away(TrigLUT.cos(pParty->_viewYaw + 1024), TrigLUT.sin(pParty->_viewYaw + 1024), 0);
    game.teleportTo(map, door + away * 250, yaw, pitch);
    auto locations = tapes.custom([] { return pParty->pos.xy(); });
    auto beaconOwners = tapes.custom([] {
        std::vector<size_t> result;
        for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
            if (pParty->pCharacters.rosterAt(roster).vBeacons[4])
                result.push_back(roster);
        return result;
    });
    auto mana = tapes.custom([] {
        return std::array{pParty->pCharacters.rosterAt(2).mana, pParty->pCharacters.rosterAt(7).mana};
    });
    test.startTaping();
    game.tick();
    const auto markedLocation = locations.back();
    game.castSpell(2, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_SetTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot4");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(beaconOwners, tape(std::vector<size_t>{}, std::vector<size_t>{2}));
    ASSERT_NO_FATAL_FAILURE(recover(game, 2));
    game.teleportTo(map, door, yaw, pitch);
    ASSERT_NO_FATAL_FAILURE(clickInnDoor(game));
    ASSERT_NO_FATAL_FAILURE(dismissMemberAhead(game));
    ASSERT_NO_FATAL_FAILURE(rehireMemberAtEnd(game));
    game.goToGame();
    ASSERT_NE(locations.back(), markedLocation);
    game.castSpell(1, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_RecallTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot4");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(locations.back(), markedLocation);
    EXPECT_EQ(beaconOwners, tape(std::vector<size_t>{}, std::vector<size_t>{2}));
    const int cost = pSpellDatas[SPELL_WATER_LLOYDS_BEACON].mana_per_skill[MASTERY_GRANDMASTER];
    const int otherMana = mana.front()[1];
    EXPECT_EQ(mana, tape(std::array{100, otherMana}, std::array{100 - cost, otherMana}, std::array{100 - 2 * cost, otherMana}));
}

GAME_TEST(MM8Round52Custom, RecruitFileLookDrawsOnItsFaceAndOtherwiseKeepsTheNativeBody) {
    // A recruits.json recruit that names a registered look draws it when hired and again after a reload. When the
    // pack lacks the look, or registers it on another face, the recruit keeps her native face's portraits and doll.
    const int face = recruitFace(CLASS_MM8_KNIGHT);
    const int otherFace = face == 0 ? 2 : 0;
    const auto onFace = recruitLook(face, false);
    const auto onOtherFace = recruitLook(otherFace, false);
    const std::array<const mm8::AppearanceCatalog *, 3> packs = {&onFace, nullptr, &onOtherFace};
    auto quads = tapes.hudQuads();
    for (const auto *pack : packs) {
        const bool drawn = pack == &onFace;
        SCOPED_TRACE(pack == &onFace ? "look on her face" : pack ? "look on another face" : "no pack");
        game.goToMainMenu();
        auto previous = std::exchange(engine->_mm8SessionResources,
            recruitProvider(recruitManifest(CLASS_MM8_KNIGHT, face, face, true), pack));
        ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
        ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
        ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
        ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
        game.goToGame();
        ASSERT_EQ(pParty->pCharacters.size(), 2u);
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), recruitRoster());
        for (bool reloaded : {false, true}) {
            SCOPED_TRACE(reloaded ? "after a reload" : "after the hire");
            if (reloaded)
                ASSERT_NO_FATAL_FAILURE(reloadCapturedSession(game));
            test.startTaping();
            game.tick();
            test.stopTaping();
            const Character &recruit = pParty->pCharacters[1];
            EXPECT_EQ(recruit.uCurrentFace, face);
            EXPECT_FALSE(recruit.mm8Appearance); // The look is derived from the providers and never saved.
            GraphicsImage *portrait = registeredMM8Portrait(recruit, 0);
            EXPECT_EQ(portrait != nullptr, drawn);
            if (portrait)
                EXPECT_EQ(portrait->rgba()[40][30], portraitColor);
            EXPECT_EQ(prepareMM8AppearancePaperdoll(recruit, false) != nullptr, drawn);
            const auto hud = slotPortrait(quads.back(), 1);
            ASSERT_TRUE(hud);
            if (drawn)
                EXPECT_EQ(*hud, "");
            else
                EXPECT_TRUE(hud->starts_with(portraitStem(face))) << *hud;
        }
    }
}

GAME_TEST(MM8Round52Custom, RecruitMoodsVoiceAndBodyFollowHerDefinition) {
    // A recruits.json recruit wears her portrait face's moods and body and speaks with her own voice, which here belongs
    // to the other sex. With a registered look every mood frame draws the look's own picture for that frame.
    const int face = recruitFace(CLASS_MM8_CLERIC);
    const int voice = otherSexVoice(face);
    const auto look = recruitLook(face, true);
    const auto moods = portraitMoods();
    ASSERT_FALSE(moods.empty());
    auto quads = tapes.hudQuads();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    for (bool registered : {false, true}) {
        SCOPED_TRACE(registered ? "registered look" : "native art");
        game.goToMainMenu();
        auto previous = std::exchange(engine->_mm8SessionResources,
            recruitProvider(recruitManifest(CLASS_MM8_CLERIC, face, voice, registered), registered ? &look : nullptr));
        ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
        ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
        ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
        ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
        game.goToGame();
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), recruitRoster());
        Character &recruit = pParty->pCharacters[1];
        EXPECT_EQ(recruit.uCurrentFace, face);
        EXPECT_EQ(recruit.uVoiceID, voice);
        EXPECT_EQ(recruit.uPrevVoiceID, voice);
        EXPECT_EQ(recruit.uSex, mm8::portraitRules().sexes[face]); // Native GetSex follows the face, not the voice.
        if (registered) {
            EXPECT_NE(prepareMM8AppearancePaperdoll(recruit, false), nullptr);
        } else {
            const auto layers = makeMM8PaperdollLayers(recruit, false);
            EXPECT_TRUE(std::ranges::contains(layers, mm8PaperdollFaces()[face].body, &MM8PaperdollLayer::image));
        }
        for (const auto &[mood, pictures] : moods) {
            if (mood == PORTRAIT_TALK)
                continue; // Talking draws the frames its own talk animation picks.
            SCOPED_TRACE(std::to_underlying(mood));
            recruit.portrait = PORTRAIT_NORMAL; // Condition and stone moods refuse to give way to the next mood.
            recruit.playEmotion(mood, Duration::fromRealtimeSeconds(60));
            test.startTaping();
            game.tick();
            test.stopTaping();
            const auto hud = slotPortrait(quads.back(), 1);
            ASSERT_TRUE(hud);
            if (!registered) {
                std::set<std::string> expected;
                for (int picture : pictures)
                    expected.insert(portraitPicture(face, picture));
                EXPECT_TRUE(expected.contains(*hud)) << *hud;
                continue;
            }
            EXPECT_EQ(*hud, "");
            const int frame = recruit.portraitImageIndex;
            EXPECT_TRUE(pictures.contains(frame + 1)) << frame;
            GraphicsImage *portrait = registeredMM8Portrait(recruit, frame);
            ASSERT_NE(portrait, nullptr);
            EXPECT_EQ(portrait->rgba()[40][30], frameColor(frame));
        }
        recruit.portrait = PORTRAIT_NORMAL;
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 1);
        game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
        Item artifact;
        mm8::setItemIdIntoNull(&artifact, static_cast<ItemId>(515), std::to_underlying(ITEM_IDENTIFIED)); // A Knight-only artifact.
        artifact.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 197);
        if (mm8::nativeSkill(artifact.skill()))
            recruit.setSkillValue(artifact.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Only the class gate refuses.
        pParty->alignment = PartyAlignment_Neutral;
        pParty->setHoldingItem(artifact);
        const size_t speechMark = speeches.flatten().size();
        const size_t soundMark = sounds.flatten().size();
        test.startTaping();
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
        game.tick();
        test.stopTaping();
        EXPECT_EQ(pParty->pPickedItem.itemId, artifact.itemId); // A Cleric can't wear it.
        const auto spoken = speeches.flatten();
        EXPECT_EQ(std::vector(spoken.begin() + speechMark, spoken.end()), std::vector{SPEECH_CANT_EQUIP});
        std::vector<int> voices;
        const auto played = sounds.flatten();
        for (auto sound = played.begin() + soundMark; sound != played.end(); ++sound)
            if (speechVoice(*sound) >= 0)
                voices.push_back(speechVoice(*sound));
        EXPECT_EQ(voices, std::vector{voice});
        pParty->takeHoldingItem();
        game.goToGame();
    }
}

GAME_TEST(MM8Round52Custom, RecruitSourcesKeepTheirIdentityAsThePartyClosesUpAndSheRejoins) {
    // A custom recruit's summon, fire bolts, beacon, Water Walk, queued First Aid and HUD portrait stay hers when a
    // member ahead of her leaves and the party closes up, and when she herself leaves and rejoins at the end.
    // Water Walk ends with its departing caster, as natively.
    const int face = recruitFace(CLASS_MM8_LICH);
    const auto look = recruitLook(face, false);
    game.goToMainMenu();
    auto previous = std::exchange(engine->_mm8SessionResources,
        recruitProvider(recruitManifest(CLASS_MM8_LICH, face, face, true), &look));
    ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
    const Vec3f door = pParty->pos;
    const int doorYaw = pParty->_viewYaw * 360 / 2048;
    const int doorPitch = pParty->_viewPitch * 360 / 2048;
    const std::string ahead = pParty->pCharacters.rosterAt(1).name; // The first Dagger Wound load registers roster 1 and 7 here.
    const std::string behind = pParty->pCharacters.rosterAt(7).name;
    ASSERT_NO_FATAL_FAILURE(hire(game, ahead));
    ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
    ASSERT_NO_FATAL_FAILURE(hire(game, behind));
    const auto roster = recruitRoster();
    ASSERT_TRUE(roster);
    ASSERT_EQ(partyOrder(), (std::vector<size_t>{0, 1, *roster, 7}));
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Disabled;
    Character &source = pParty->pCharacters.rosterAt(*roster);
    source.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    source.setSkillValue(SKILL_FIRE, CombinedSkillValue(5, MASTERY_NOVICE));
    source.setSkillValue(SKILL_BODY, CombinedSkillValue(5, MASTERY_NOVICE));
    source.setSpellKnown(SPELL_WATER_LLOYDS_BEACON);
    source.setSpellKnown(SPELL_WATER_WATER_WALK);
    source.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    source.setSpellKnown(SPELL_BODY_FIRST_AID);
    source.mana = 1000; // Explicit spell/skill prerequisite, not acquisition or resource progression.
    const Pid sourcePid = mm8::worldCharacterSource(pParty->pCharacters, 2);
    ASSERT_EQ(sourcePid, Pid(OBJECT_Character, *roster));
    Item scroll;
    mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(381));
    pParty->setHoldingItem(scroll);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(2) + Pointi(31, 40));
    game.tick(2);
    int summon = -1;
    for (const auto &actor : pActors)
        if (actor.summonerId == sourcePid)
            summon = actor.id;
    ASSERT_GE(summon, 0);
    ASSERT_NO_FATAL_FAILURE(recover(game, *roster));
    game.castSpell(2, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressGuiButton("LloydsBook_SetTab");
    game.tick();
    game.pressGuiButton("LloydsBook_Slot4");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(source.vBeacons[4]);
    const LloydBeacon beacon = *source.vBeacons[4];
    ASSERT_NO_FATAL_FAILURE(recover(game, *roster));
    source.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_MASTER));
    game.castSpell(2, SPELL_WATER_WATER_WALK);
    game.tick();
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Active());
    ASSERT_EQ(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].caster, static_cast<int>(*roster));
    ASSERT_NO_FATAL_FAILURE(recover(game, *roster));
    game.teleportTo(engine->_currentLoadedMapId, door, doorYaw + 180, 0);
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + forward * 1000, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    game.tick();
    game.castSpell(2, SPELL_FIRE_FIRE_BOLT);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const auto flightsNow = [sourcePid] {
        std::vector<int> result;
        for (size_t index = 0; index < pSpriteObjects.size(); ++index) {
            const auto &sprite = pSpriteObjects[index];
            if (sprite.uObjectDescID && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT && sprite.spell_caster_pid == sourcePid)
                result.push_back(index);
        }
        return result;
    };
    const auto flights = flightsNow();
    ASSERT_FALSE(flights.empty());
    game.teleportTo(engine->_currentLoadedMapId, door, doorYaw, doorPitch);
    ASSERT_NO_FATAL_FAILURE(clickInnDoor(game));
    ASSERT_EQ(flightsNow(), flights);
    source.timeToRecovery = 0_ticks; // Recovery fixture for the queued First Aid below.
    Character &patient = pParty->pCharacters.rosterAt(7);
    patient.health = 1;
    auto order = tapes.custom(&partyOrder);
    auto actorOwner = tapes.custom([summon] { return pActors[summon].summonerId; });
    auto projectileOwners = tapes.custom([flights] {
        std::vector<Pid> result;
        for (int index : flights)
            result.push_back(pSpriteObjects[index].spell_caster_pid);
        return result;
    });
    auto beacons = tapes.custom([&source] { return source.vBeacons[4] ? source.vBeacons[4]->uBeaconTime : Time(); });
    auto water = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Active(); });
    auto health = tapes.custom([&patient] { return patient.health; });
    auto quads = tapes.hudQuads();
    const auto registeredSlot = [&quads] {
        // Party slot whose HUD portrait drew registered art on the last frame, or -1.
        for (int slot = 0; slot < static_cast<int>(pParty->pCharacters.size()); ++slot)
            if (slotPortrait(quads.back(), slot) == std::optional<std::string>(""))
                return slot;
        return -1;
    };
    test.startTaping();
    game.tick();
    EXPECT_EQ(registeredSlot(), 2);
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    // Already-confirmed queue fields are a component fixture, separate from target-picker input.
    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_BODY_FIRST_AID, 2, {}, {}));
    ASSERT_TRUE(pGUIWindow_CastTargetedSpell);
    auto *queued = pGUIWindow_CastTargetedSpell->spellInfo();
    queued->flags &= ~ON_CAST_CastingInProgress;
    queued->targetPid = Pid();
    queued->targetCharacterIndex = 3;
    pGUIWindow_CastTargetedSpell = nullptr;
    mouse->SetCursorImage("MICON1");
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    EXPECT_EQ(partyOrder(), (std::vector<size_t>{0, *roster, 7}));
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(registeredSlot(), 1);
    EXPECT_TRUE(slotPortrait(quads.back(), 2).value_or("").starts_with(portraitStem(pParty->pCharacters[2].uCurrentFace)));
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, sourcePid), &source);
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, sourcePid), std::optional<size_t>(1));
    game.pressGuiButton("Game_Character2");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), *roster);
    ASSERT_NO_FATAL_FAILURE(dismissSelected(game));
    EXPECT_EQ(partyOrder(), (std::vector<size_t>{0, 7}));
    EXPECT_EQ(registeredSlot(), -1);
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, sourcePid), &source);
    EXPECT_FALSE(mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, sourcePid));
    ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
    EXPECT_EQ(registeredSlot(), 2);
    test.stopTaping();
    EXPECT_EQ(partyOrder(), (std::vector<size_t>{0, 7, *roster}));
    EXPECT_EQ(mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, sourcePid), std::optional<size_t>(2));
    EXPECT_EQ(order, tape(std::vector<size_t>{0, 1, *roster, 7}, std::vector<size_t>{0, *roster, 7},
        std::vector<size_t>{0, 7}, std::vector<size_t>{0, 7, *roster}));
    EXPECT_EQ(actorOwner, tape(sourcePid));
    EXPECT_EQ(projectileOwners, tape(std::vector<Pid>(flights.size(), sourcePid)));
    EXPECT_EQ(beacons, tape(beacon.uBeaconTime));
    EXPECT_EQ(water, tape(true, false));
    EXPECT_EQ(health, tape(1, 16)); // Novice First Aid at rank 5 heals 15.
    EXPECT_EQ(source.vBeacons[4]->image, beacon.image);
}

GAME_TEST(MM8Round52Custom, LichVoicesRefuseToRestWithTheirOwnTake) {
    // Voices 25 to 27 read their speech takes from MM7's table, past the end of each voice's row. MM8 recorded one
    // take of "can't rest here" for each of them, MM7's row gave them two, so a refusal could play a take MM8 never plays.
    const std::array<std::pair<int, SoundId>, 3> voices = {{
        {25, static_cast<SoundId>(7544)}, {26, static_cast<SoundId>(7644)}, {27, static_cast<SoundId>(7744)}}};
    const int face = recruitFace(CLASS_MM8_CLERIC);
    for (const auto &[voice, take] : voices) {
        SCOPED_TRACE(voice);
        test.prepareForNextTest(); // A call tape can only be created once between resets.
        game.goToMainMenu();
        auto previous = std::exchange(engine->_mm8SessionResources,
            recruitProvider(recruitManifest(CLASS_MM8_CLERIC, face, voice, false), nullptr));
        ScopeGuard swap([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
        ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
        ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
        ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
        game.goToGame();
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), recruitRoster());
        ASSERT_EQ(pParty->pCharacters[1].uVoiceID, voice);
        engine->config->debug.NoDamage.setValue(true);
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        game.spawnMonster(pParty->pos + forward * 1000, static_cast<MonsterId>(4), SPAWN_DUMMY);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 1);
        auto speeches = tapes.speeches();
        auto sounds = tapes.sounds();
        test.startTaping();
        for (int press = 0; press < 16; ++press) {
            game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_REST));
            game.tick();
        }
        test.stopTaping();
        // A tape keeps one of two equal frames in a row, so these compare which speeches and takes were heard.
        const auto said = speeches.flatten();
        EXPECT_EQ(std::set(said.begin(), said.end()), std::set{SPEECH_CANT_REST_HERE}); // The monster stands too close to rest.
        std::set<SoundId> spoken;
        for (SoundId sound : sounds.flatten())
            if (speechVoice(sound) >= 0)
                spoken.insert(sound);
        EXPECT_EQ(spoken, std::set{take});
    }
}

GAME_TEST(MM8Round52Custom, NativeLichSetGivesARecruitWithALookTheLichFace) {
    // A native transformation replaces a recruit's registered look. The Lich promotion gives her MM8's Lich face and
    // voice for her sex, and her look, which belongs to her old face, stops drawing.
    const int face = recruitFace(CLASS_MM8_NECROMANCER);
    const int lichFace = mm8::portraitRules().sexes[face] == SEX_FEMALE ? 27 : 26;
    const auto look = recruitLook(face, false);
    game.goToMainMenu();
    auto previous = std::exchange(engine->_mm8SessionResources,
        recruitProvider(recruitManifest(CLASS_MM8_NECROMANCER, face, face, true), &look));
    const bool emptyTargets = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restore([&] {
        game.goToMainMenu();
        engine->_mm8SessionResources = std::move(previous);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(emptyTargets);
        engine->config->debug.NoDamage.setValue(noDamage);
    });
    ASSERT_NO_FATAL_FAILURE(startOnTheIsland(game));
    ASSERT_NO_FATAL_FAILURE(enterRecruitInn(game));
    ASSERT_NO_FATAL_FAILURE(hire(game, recruitName));
    game.goToGame();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), recruitRoster());
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    engine->config->debug.NoDamage.setValue(true); // The Lich promoter lives on a late map.
    ASSERT_NO_FATAL_FAILURE(lich_test::giveItem(pParty->pCharacters.rosterIdAt(0)));
    ASSERT_NO_FATAL_FAILURE(lich_test::openInitial(game));
    game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, lich_test::jar); });
    auto faces = tapes.custom([] { return pParty->pCharacters[1].uCurrentFace; });
    auto voices = tapes.custom([] { return pParty->pCharacters[1].uVoiceID; });
    auto drawn = tapes.custom([] { return registeredMM8Portrait(pParty->pCharacters[1], 0) != nullptr; });
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(lich_test::choose(game, lich_test::initialEvent));
    game.goToGame();
    game.tick();
    test.stopTaping();
    const Character &recruit = pParty->pCharacters[1];
    EXPECT_EQ(recruit.classType, CLASS_MM8_LICH);
    EXPECT_EQ(faces, tape(face, lichFace));
    EXPECT_EQ(voices, tape(face, lichFace));
    EXPECT_EQ(drawn, tape(true, false));
    EXPECT_EQ(recruit.uPrevFace, face);
    EXPECT_EQ(recruit.uPrevVoiceID, face);
    EXPECT_TRUE(recruit.mm8RecruitAppearance); // Her definition still names the look, for her old face.
    const auto hud = slotPortrait(quads.back(), 1);
    ASSERT_TRUE(hud);
    EXPECT_TRUE(hud->starts_with(portraitStem(lichFace))) << *hud;
}
