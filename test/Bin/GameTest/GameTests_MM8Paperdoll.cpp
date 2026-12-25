#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <tuple>
#include <vector>

#include <glad/gl.h> // NOLINT: not a C system header.

#include "Testing/Game/GameTest.h"
#include "MM8PrivateModsTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Data/AwardEnumFunctions.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8AppearanceManifest.h"
#include "Engine/MM8/MM8AppearanceScene.h"
#include "Engine/MM8/MM8AppearanceRaster.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8AppearanceState.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Spells/Spells.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/MM8PartyCreation.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIPopup.h"

#include "Io/KeyboardActionMapping.h"
#include "Io/Mouse.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/Json/Json.h"
#include "Library/Image/ImageFunctions.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Image/Png.h"
#include "Library/LodFormats/LodImage.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"

#include "OffscreenCaptureForTest.h"
#include "MM8PaperdollAuditHelpers.h"

static constexpr int vampireFace = 13; // A female vampire, drawn on the shared female body.
static constexpr ItemId leatherJerkin = static_cast<ItemId>(84);
static constexpr ItemId walkingBoots = static_cast<ItemId>(132);

static void createPaperdollHero(EngineController &game, std::optional<int> face = std::nullopt) {
    // Creates the MM8 hero with the given face, or the default one, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int press = 0; face && press < mm8::kClassFaceCount && pParty->pCharacters[0].uCurrentFace != *face; ++press) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    if (face)
        ASSERT_EQ(pParty->pCharacters[0].uCurrentFace, *face);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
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
}


static void fillPaperdollParty() {
    // Input-created protagonist plus four nonadjacent native roster owners, including the final retained slot.
    for (int roster : {2, 20, 24, 49}) {
        EvtInstruction add(EVENT_Add);
        add.data.variable_descr.type = VAR_MM8_Players;
        add.data.variable_descr.value = roster;
        ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
    }
    ASSERT_EQ(pParty->pCharacters.size(), 5);
}

static ItemId paperdollItem(std::string_view picture) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].iconName == picture)
            return id;
    throw Exception("Missing native paperdoll test definition '{}'", picture);
}

static ItemId paperdollItemType(ItemType type) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == type)
            return id;
    throw Exception("Missing native paperdoll test item type");
}

static InventoryEntry equipPaperdollItem(Character *character, ItemSlot slot, ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    if (mm8::nativeSkill(item.skill()))
        character->setSkillValue(item.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto context = mm8::liveInventoryContext();
    return character->inventory.tryEquip(slot, item, {id, context.definition(id).footprint});
}

static Pointi paperdollHit(int index) {
    for (int y = 24; y < 345; ++y)
        for (int x = 476; x < 640; ++x)
            if (equipmentHitMap.query({x, y}, -1) == index)
                return {x, y};
    throw Exception("Equipped physical owner {} has no paperdoll hit pixels", index);
}

static void openPaperdollInventory(EngineController &game) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
}

struct RegisteredPaperdollOptions {
    bool ringThumbnail = false;
    int wireFace = 0;
    int templateFace = 20;
    bool clippedFreeArm = false;
    bool distinctRingTargets = false;
    bool clippedSixthRing = false;
    bool creationEquipment = false;
};

static RgbaImage nativeAppearanceCanvas(RgbaImageView source, Sizei target) {
    // Native Inn/creation controls stretch their source rectangles into these fixed presentation canvases.
    auto result = RgbaImage::uninitialized(target);
    for (int y = 0; y < target.h; ++y)
        for (int x = 0; x < target.w; ++x)
            result[y][x] = source[(2 * y + 1) * source.height() / (2 * target.h)][(2 * x + 1) * source.width() / (2 * target.w)];
    return result;
}

static mm8::AppearanceCatalog registeredPaperdollCatalog(const Character &character, RegisteredPaperdollOptions options = {}) {
    const mm8::AppearanceModelRef modelRef{"test:render-model", 3};
    const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, modelRef, options.templateFace, *pItemTable);
    std::vector<RgbaImage> pixels;
    std::vector<mm8::AppearanceAssetInput> assetInputs;
    pixels.reserve(64);
    const auto add = [&](RgbaImage image) {
        const std::string id = "test:render-image-" + std::to_string(pixels.size());
        pixels.push_back(std::move(image));
        assetInputs.push_back({id, pixels.back()});
        return mm8::AppearanceImageBinding{id, std::nullopt};
    };
    std::map<std::string, mm8::AppearanceImageBinding> loaded;
    std::map<std::string, std::vector<mm8::AppearanceImageLayer>> poses;
    std::map<std::tuple<int, std::string, std::string>, std::vector<mm8::AppearanceImageLayer>> fits;
    const auto collect = [&](const Character &native) {
        for (const auto &layer : makeMM8PaperdollLayers(native, true)) {
            if (layer.appearancePose.empty() && !layer.appearanceFit)
                continue;
            auto *image = assets->getMM8PaperdollIcon(layer.image, layer.rotateOffhand);
            const std::string key = layer.image + (layer.rotateOffhand ? ":rotated" : "");
            auto found = loaded.find(key);
            if (found == loaded.end())
                found = loaded.emplace(key, add(RgbaImage::copy(image->rgba()))).first;
            Pointi position = layer.position - mm8PaperdollViewport.topLeft();
            if (layer.rotateOffhand)
                position.y -= image->height();
            if (layer.centered)
                position -= Pointi(image->width() / 2, image->height() / 2);
            const mm8::AppearanceImageLayer selected{found->second, position, layer.rectangularHit};
            if (!layer.appearancePose.empty())
                poses.try_emplace(layer.appearancePose, std::vector{selected});
            if (layer.appearanceFit) {
                const auto &fit = *layer.appearanceFit;
                fits.try_emplace(std::tuple(fit.nativeItem, fit.pose, fit.part), std::vector{selected});
            }
        }
    };
    Character native = character;
    native.uCurrentFace = options.templateFace;
    collect(native);
    if (auto entry = native.inventory.entry(ITEM_SLOT_MAIN_HAND))
        (void)native.inventory.take(entry);
    if (auto entry = native.inventory.entry(ITEM_SLOT_OFF_HAND))
        (void)native.inventory.take(entry);
    collect(native);
    if (!equipPaperdollItem(&native, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_TWO_HANDED)))
        throw Exception("Registered render fixture cannot build the native two-handed pose");
    collect(native);
    for (const auto &[type, slot] : std::array{std::pair{ITEM_TYPE_HELMET, ITEM_SLOT_HELMET},
                                            std::pair{ITEM_TYPE_BOOTS, ITEM_SLOT_BOOTS}}) {
        if (!mm8::canWearByAppearance(native.uCurrentFace, type))
            continue;
        if (!equipPaperdollItem(&native, slot, paperdollItemType(type)))
            throw Exception("Registered render fixture cannot collect the native head/feet fits");
    }
    collect(native);
    if (options.creationEquipment) {
        native.inventory.clear();
        for (Skill skill : {SKILL_SWORD, SKILL_LEATHER, SKILL_SHIELD}) {
            const int id = mm8::creationItems()[*mm8::nativeSkill(skill)].item;
            if (!id)
                throw Exception("Appearance profile fixture needs a native starting equipment grant");
            const auto slot = mm8::equipSlot(pItemTable->items[static_cast<ItemId>(id)].type);
            if (!slot || !equipPaperdollItem(&native, *slot, static_cast<ItemId>(id)))
                throw Exception("Appearance profile fixture cannot collect its native starting fit");
        }
        collect(native);
        (void)native.inventory.take(native.inventory.entry(ITEM_SLOT_MAIN_HAND));
        (void)native.inventory.take(native.inventory.entry(ITEM_SLOT_OFF_HAND));
        collect(native);
    }
    mm8::AppearanceModelDefinition model{modelRef, {173, 378}, {}, {}};
    for (const auto &pose : contract.poses) {
        auto layers = poses.at(pose);
        if (options.clippedFreeArm && pose == "right-free")
            for (auto &layer : layers)
                layer.position = {0, 350};
        model.poses.push_back({pose, std::move(layers)});
    }
    for (const auto &key : contract.equipment) {
        const auto found = fits.find({key.nativeItem, key.pose, key.part});
        if (options.ringThumbnail && key.part.starts_with("ring-")) {
            const int index = key.part.back() - '1';
            const Recti target = options.clippedSixthRing && index == 5 ? Recti(10, 350, 32, 20) :
                options.distinctRingTargets ? Recti(10 + index % 3 * 50, 170 + index / 3 * 50, 32, 32) : Recti(90, 200, 32, 32);
            model.equipment.push_back({key, {}, target});
        } else if (found != fits.end()) {
            model.equipment.push_back({key, found->second});
        } else if (std::ranges::find(contract.mayHide, key) != contract.mayHide.end()) {
            model.equipment.push_back({key, {}, std::nullopt, true});
        } else {
            model.equipment.push_back({key, {}, Recti(12, 40, 24, 24)});
        }
    }
    mm8::AppearanceDefinition definition;
    definition.identity = {character.uCurrentFace, mm8::AppearanceRef{"test:render-face", 2}};
    definition.name = "Registered Minotaur renderer fixture";
    definition.model = modelRef;
    const std::string portrait = mm8::portraitRules().stems[options.templateFace] + "01";
    definition.portraits.fill(add(RgbaImage::copy(assets->getIcon(portrait)->rgba())));
    definition.innBust = add(nativeAppearanceCanvas(assets->getMM8PaperdollIcon(mm8NativeInnBustName(options.templateFace), false)->rgba(), {63, 73}));
    const auto room = mm8::executable().string(mm8::executable().u32(0x4FEB10 + options.templateFace * 4));
    if (!room || room->empty())
        throw Exception("Registered render fixture has no selected native creation room");
    definition.creationBackground = add(nativeAppearanceCanvas(assets->getMM8PaperdollIcon(*room, false)->rgba(), {172, 378}));
    return {GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assetInputs};
}

static std::unique_ptr<MM8SessionResourceBundle> registeredPaperdollBundle(const mm8::AppearanceCatalog &catalog) {
    if (engine->_mm8SessionResources->promotionQuestBindings())
        throw Exception("Registered render fixture requires the unmodified native startup provider");
    const auto &base = engine->_mm8SessionResources->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs input{games, base.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    input.additionalNpcDomains = base.additionalNpcDomains;
    input.forkContext = base.forkContext;
    input.customRecruits = base.customRecruits;
    input.classForms = base.classForms;
    input.appearances = &catalog;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, input);
}

class RegisteredPaperdollFixture {
 public:
    explicit RegisteredPaperdollFixture(EngineController &game, RegisteredPaperdollOptions options = {}) : _game(game) {
        createPaperdollHero(game);
        fillPaperdollParty();
        Character &hero = pParty->pCharacters[4];
        hero.inventory.clear();
        hero.uCurrentFace = options.wireFace;
        hero.classType = *mm8::engineClass(0);
        hero.mm8ClassForm.reset();
        hero.name = "Registered model fixture";
        GameUI_ReloadPlayerPortraits(4, options.wireFace);
        if (!equipPaperdollItem(&hero, ITEM_SLOT_ARMOUR, paperdollItem("item084")) ||
            !equipPaperdollItem(&hero, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED)) ||
            !equipPaperdollItem(&hero, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SHIELD)))
            throw Exception("Registered render fixture cannot equip its native baseline");
        if (options.ringThumbnail && !equipPaperdollItem(&hero, ITEM_SLOT_RING1, paperdollItemType(ITEM_TYPE_RING)))
            throw Exception("Registered render fixture cannot equip its thumbnail ring");
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        openPaperdollInventory(game);
        game.runGameRoutine([&] {
            auto catalog = registeredPaperdollCatalog(hero, options);
            auto candidate = registeredPaperdollBundle(catalog);
            _previous = std::move(engine->_mm8SessionResources);
            engine->_mm8SessionResources = std::move(candidate);
        });
    }

    ~RegisteredPaperdollFixture() {
        _game.runGameRoutine([&] {
            for (auto &character : pParty->pCharacters) {
                character.mm8Appearance.reset();
                character.mm8PreviousAppearance.reset();
            }
            resetMM8AppearanceGraphics();
            if (_previous)
                engine->_mm8SessionResources = std::move(_previous);
        });
    }

    void select() {
        pParty->pCharacters[4].mm8Appearance = choice();
        _game.tick();
    }

    static mm8::AppearanceSelection choice() { return {{"test:render-face", 2}, {"test:render-model", 3}}; }

 private:
    EngineController &_game;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

static Pointi registeredPaperdollHit(int owner) {
    for (int y = 0; y < mm8PaperdollViewport.h; ++y)
        for (int x = 0; x < mm8PaperdollViewport.w; ++x) {
            const Pointi point = mm8PaperdollViewport.topLeft() + Pointi(x, y);
            if (mm8PaperdollItemAt(point) == owner)
                return point;
        }
    throw Exception("Registered equipped owner {} has no projected hit pixel", owner);
}

GAME_TEST(MM8AppearanceRendering, RegisteredFifthMemberUsesProjectedPixelsAndRetainsThePickedRawItem) {
    RegisteredPaperdollFixture fixture(game);
    auto &hero = pParty->pCharacters[4];
    auto main = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(main);
    ASSERT_TRUE(main->mm8RawRecord);
    main->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0x6d);
    const ItemId id = main->itemId;
    const int owner = main.index();
    const auto original = *main->mm8RawRecord;
    const int count = hero.inventory.size();
    fixture.select();
    EXPECT_EQ(hero.uCurrentFace, 0);
    EXPECT_TRUE(std::ranges::equal(hero.inventory.entry(owner)->mm8RawRecord->bytes(), original.bytes()));
    const Pointi hit = registeredPaperdollHit(owner);
    EXPECT_EQ(equipmentHitMap.query(hit, -1), -1);
    game.pressAndReleaseButton(BUTTON_LEFT, hit);
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, id);
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_EQ(hero.inventory.size(), count - 1);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    for (size_t offset = 0; offset < MM8ItemRecord::byteSize; ++offset)
        if (offset != std::to_underlying(MM8ItemByte::BODY_SLOT))
            EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->bytes()[offset], original.bytes()[offset]) << offset;
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    for (int y = 367; y < 480; ++y)
        EXPECT_EQ(mm8PaperdollItemAt({550, y}), -1);
}

GAME_TEST(MM8AppearanceRendering, CacheReusesUnchangedFramesAndRefusesStaleSelectionsAndProviderGenerations) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    const int owner = hero.inventory.entry(ITEM_SLOT_MAIN_HAND).index();
    const Pointi hit = registeredPaperdollHit(owner);
    game.runGameRoutine([&] {
        const auto *first = prepareMM8AppearancePaperdoll(hero, ringscreenactive());
        ASSERT_NE(first, nullptr);
        const auto revision = first->revision;
        EXPECT_EQ(prepareMM8AppearancePaperdoll(hero, ringscreenactive())->revision, revision);
        releaseMM8AppearanceTextures();
        EXPECT_EQ(prepareMM8AppearancePaperdoll(hero, ringscreenactive())->revision, revision);
        EXPECT_EQ(mm8PaperdollItemAt(hit), owner);
        hero.mm8Appearance->model.version++;
        EXPECT_EQ(mm8PaperdollItemAt(hit), -1);
        EXPECT_THROW((void)prepareMM8AppearancePaperdoll(hero, ringscreenactive()), Exception);
        hero.mm8Appearance = RegisteredPaperdollFixture::choice();
        const auto restored = prepareMM8AppearancePaperdoll(hero, ringscreenactive())->revision;
        EXPECT_GT(restored, revision);
        auto catalog = registeredPaperdollCatalog(hero);
        auto replacement = registeredPaperdollBundle(catalog);
        engine->_mm8SessionResources = std::move(replacement);
        EXPECT_EQ(mm8PaperdollItemAt(hit), -1);
        EXPECT_GT(prepareMM8AppearancePaperdoll(hero, ringscreenactive())->revision, restored);
        EXPECT_EQ(mm8PaperdollItemAt(hit), owner);
        hero.mm8Appearance.reset();
        EXPECT_EQ(mm8PaperdollItemAt(hit), -1);
        EXPECT_EQ(prepareMM8AppearancePaperdoll(hero, ringscreenactive()), nullptr);
    });
    game.tick();
}

GAME_TEST(MM8AppearanceRendering, ExplicitThumbnailRectangleRemovesTheExactRingThroughOrdinaryDetailInput) {
    RegisteredPaperdollFixture fixture(game, {.ringThumbnail = true});
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    auto ring = hero.inventory.entry(ITEM_SLOT_RING1);
    ASSERT_TRUE(ring);
    const int owner = ring.index();
    const ItemId id = ring->itemId;
    game.pressAndReleaseButton(BUTTON_LEFT, {610, 310});
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    const Pointi point = mm8PaperdollViewport.topLeft() + Pointi(90, 200);
    EXPECT_EQ(mm8PaperdollItemAt(point), owner);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, id);
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(hero.uCurrentFace, 0);
}

GAME_TEST(MM8AppearanceRendering, HudUsesExactRegisteredPortraitFramesWithoutMutatingNativeSlotCaches) {
    RegisteredPaperdollFixture fixture(game);
    auto &hero = pParty->pCharacters[4];
    auto *native = game_ui_player_faces[4][0];
    auto quads = tapes.hudQuads();
    fixture.select();
    test.startTaping();
    game.tick();
    EXPECT_TRUE(quads.back().contains(DrawnQuad{"", mm8HudPortraitPosition(4)}));
    game.runGameRoutine([&] {
        auto *first = registeredMM8Portrait(hero, 0);
        ASSERT_NE(first, nullptr);
        EXPECT_NE(first, native);
        EXPECT_EQ(first->size(), Sizei(59, 79));
        EXPECT_EQ(registeredMM8Portrait(hero, 55), first);
        EXPECT_EQ(game_ui_player_faces[4][0], native);
        EXPECT_THROW((void)registeredMM8Portrait(hero, -1), Exception);
        EXPECT_THROW((void)registeredMM8Portrait(hero, 56), Exception);
        hero.mm8Appearance->model.version++;
        EXPECT_THROW((void)registeredMM8Portrait(hero, 0), Exception);
        hero.mm8Appearance = RegisteredPaperdollFixture::choice();
        EXPECT_EQ(registeredMM8Portrait(hero, 0), first);
    });
}

static Item registeredHeldEquipment(Character &character, ItemId id, uint8_t padding = 0x37) {
    Item result;
    mm8::setItemIdIntoNull(&result, id, std::to_underlying(ITEM_IDENTIFIED));
    if (mm8::nativeSkill(result.skill()))
        character.setSkillValue(result.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    result.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding);
    return result;
}

GAME_TEST(MM8AppearanceEquipment, SelectedMinotaurModelRefusesHumanShadowHelmetAndBootsBeforeMovingItems) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    const auto inventory = std::make_unique<CharacterInventory>(hero.inventory);
    for (ItemType type : {ITEM_TYPE_HELMET, ITEM_TYPE_BOOTS}) {
        const Item item = registeredHeldEquipment(hero, paperdollItemType(type));
        ASSERT_TRUE(mm8::canWearByAppearance(hero.uCurrentFace, type));
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(item.itemId));
        pParty->setHoldingItem(item);
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, *inventory));
        ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
        EXPECT_TRUE(std::ranges::equal(pParty->pPickedItem.mm8RawRecord->bytes(), item.mm8RawRecord->bytes()));
        (void)pParty->takeHoldingItem();
    }
    EXPECT_EQ(hero.uCurrentFace, 0);
}

GAME_TEST(MM8AppearanceEquipment, HumanModelAcceptsMinotaurShadowFitsAndKeepsClassArtifactRestrictions) {
    RegisteredPaperdollFixture fixture(game, {.wireFace = 20, .templateFace = 0});
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    for (const auto &[type, slot] : std::array{std::pair{ITEM_TYPE_HELMET, ITEM_SLOT_HELMET},
                                            std::pair{ITEM_TYPE_BOOTS, ITEM_SLOT_BOOTS}}) {
        const Item item = registeredHeldEquipment(hero, paperdollItemType(type));
        ASSERT_FALSE(mm8::canWearByAppearance(hero.uCurrentFace, type));
        EXPECT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(item.itemId));
        pParty->setHoldingItem(item);
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_TRUE(hero.inventory.entry(slot));
        EXPECT_EQ(hero.inventory.entry(slot)->itemId, item.itemId);
        EXPECT_EQ(hero.inventory.entry(slot)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x37);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
    const auto inventory = std::make_unique<CharacterInventory>(hero.inventory);
    const Item restricted = registeredHeldEquipment(hero, static_cast<ItemId>(516));
    EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(restricted.itemId));
    pParty->setHoldingItem(restricted);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, *inventory));
    EXPECT_EQ(pParty->pPickedItem.itemId, restricted.itemId);
    EXPECT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(paperdollItemType(ITEM_TYPE_POTION)));
    EXPECT_EQ(hero.uCurrentFace, 20);
    EXPECT_EQ(hero.classType, *mm8::engineClass(0));
}

GAME_TEST(MM8AppearanceEquipment, RemovingAWeaponRefusesBeforeRevealingACompletelyClippedFreeArm) {
    RegisteredPaperdollFixture fixture(game, {.clippedFreeArm = true});
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    const auto inventory = std::make_unique<CharacterInventory>(hero.inventory);
    const int owner = hero.inventory.entry(ITEM_SLOT_MAIN_HAND).index();
    game.pressAndReleaseButton(BUTTON_LEFT, registeredPaperdollHit(owner));
    game.tick();
    EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, *inventory));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(mm8PaperdollItemAt(registeredPaperdollHit(owner)), owner);
}

GAME_TEST(MM8AppearanceEquipment, HiddenDetailFitMustPassBeforeAutomaticallyFillingTheSixthRingSlot) {
    RegisteredPaperdollFixture fixture(game, {.ringThumbnail = true, .clippedSixthRing = true});
    auto &hero = pParty->pCharacters[4];
    const ItemId ringId = paperdollItemType(ITEM_TYPE_RING);
    for (ItemSlot slot : {ITEM_SLOT_RING2, ITEM_SLOT_RING3, ITEM_SLOT_RING4, ITEM_SLOT_RING5})
        ASSERT_TRUE(equipPaperdollItem(&hero, slot, ringId));
    fixture.select();
    ASSERT_FALSE(ringscreenactive());
    const auto inventory = std::make_unique<CharacterInventory>(hero.inventory);
    const Item ring = registeredHeldEquipment(hero, ringId);
    pParty->setHoldingItem(ring);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, *inventory));
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_RING6));
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    EXPECT_TRUE(std::ranges::equal(pParty->pPickedItem.mm8RawRecord->bytes(), ring.mm8RawRecord->bytes()));
}

GAME_TEST(MM8AppearanceEquipment, AuthoredEmptyRingTargetsAndOccupiedOwnersUseTheExactProjectedSlot) {
    RegisteredPaperdollFixture fixture(game, {.ringThumbnail = true, .distinctRingTargets = true});
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    game.pressAndReleaseButton(BUTTON_LEFT, {610, 310});
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    const ItemId ringId = paperdollItemType(ITEM_TYPE_RING);
    const Item ring = registeredHeldEquipment(hero, ringId);
    pParty->setHoldingItem(ring);
    const Pointi target = mm8PaperdollViewport.topLeft() + Pointi(111, 221);
    game.pressAndReleaseButton(BUTTON_LEFT, target);
    game.tick();
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_RING6));
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_RING2));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_RING6)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x37);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const int owner = hero.inventory.entry(ITEM_SLOT_RING6).index();
    const int count = hero.inventory.size();
    pParty->setHoldingItem(registeredHeldEquipment(hero, ringId, 0x71));
    game.pressAndReleaseButton(BUTTON_LEFT, target);
    game.tick();
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_RING6).index(), owner);
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_RING6)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x71);
    EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x37);
    EXPECT_EQ(hero.inventory.size(), count);
}

GAME_TEST(MM8AppearanceEquipment, TwoHandedAndShieldDisplacementValidateTheFinalPoseBeforeEitherOwnerMoves) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    const Item weapon = registeredHeldEquipment(hero, paperdollItemType(ITEM_TYPE_TWO_HANDED));
    pParty->setHoldingItem(weapon);
    const auto original = std::make_unique<CharacterInventory>(hero.inventory);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, *original)); // Native two-occupied-hands refusal.
    (void)pParty->takeHoldingItem();
    game.pressAndReleaseButton(BUTTON_LEFT, registeredPaperdollHit(hero.inventory.entry(ITEM_SLOT_MAIN_HAND).index()));
    game.tick();
    ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    (void)pParty->takeHoldingItem();
    const ItemId shieldId = hero.inventory.entry(ITEM_SLOT_OFF_HAND)->itemId;
    pParty->setHoldingItem(weapon);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, weapon.itemId);
    EXPECT_EQ(pParty->pPickedItem.itemId, shieldId);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_OFF_HAND)->itemId, shieldId);
    EXPECT_EQ(pParty->pPickedItem.itemId, weapon.itemId);
}

GAME_TEST(MM8AppearanceEquipment, AFullInventoryCanReplaceItsExactArmorOwnerWithoutLosingOpaqueBytes) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    const auto armor = hero.inventory.entry(ITEM_SLOT_ARMOUR);
    const int owner = armor.index();
    const Item replacement = registeredHeldEquipment(hero, armor->itemId, 0x5a);
    const auto previous = *armor->mm8RawRecord;
    const Item filler = registeredHeldEquipment(hero, paperdollItemType(ITEM_TYPE_RING));
    while (hero.inventory.size() < hero.inventory.allocationCapacity())
        ASSERT_TRUE(hero.inventory.tryAdd(filler));
    ASSERT_EQ(hero.inventory.size(), hero.inventory.allocationCapacity());
    EXPECT_FALSE(hero.inventory.canAdd(filler));
    const int count = hero.inventory.size();
    pParty->setHoldingItem(replacement);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    EXPECT_EQ(hero.inventory.size(), count);
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_ARMOUR).index(), owner);
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_ARMOUR)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x5a);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    for (size_t offset = 0; offset < MM8ItemRecord::byteSize; ++offset)
        if (offset != std::to_underlying(MM8ItemByte::BODY_SLOT))
            EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->bytes()[offset], previous.bytes()[offset]) << offset;
}

GAME_TEST(MM8AppearanceAdmission, InactiveClippedBodiesRefuseBeforeAnyLiveWorldOrReceiptPublication) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    game.goToGame();
    game.runGameRoutine([&] {
        auto &inactive = pParty->pCharacters.rosterAt(7);
        inactive.inventory.clear();
        inactive.uCurrentFace = 0;
        inactive.mm8Appearance = RegisteredPaperdollFixture::choice();
        const auto &resources = engine->_mm8SessionResources->view();
        inactive.uSex = resources.portraits.sexes[0];
        pParty->pCharacters[4].uSex = resources.portraits.sexes[0];
        EXPECT_NO_THROW(validateMM8AppearanceParty(*pParty, resources));
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const auto &name = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, name, "Appearance check", dates};
        const auto packet = captureMM8FreshSession(source, resources);
        Blob bytes;
        serialize(packet, &bytes);
        auto bad = registeredPaperdollCatalog(pParty->pCharacters[4], {.clippedFreeArm = true});
        auto replacement = registeredPaperdollBundle(bad);
        engine->_mm8SessionResources = std::move(replacement);
        const auto &selected = engine->_mm8SessionResources->view();
        const MM8StagedSession staged(bytes, selected); // Exact identities and logical layers still validate.
        EXPECT_FALSE(staged.party().pCharacters.activeIndexForRoster(7));
        EXPECT_TRUE(staged.party().pCharacters.rosterAt(7).mm8Appearance);
        const auto before = std::make_unique<Party>(*pParty);
        const auto generation = mm8SessionBackingGeneration();
        const auto slot = engine->_lastLoadedSaveFileName;
        EXPECT_THROW(validateMM8AppearanceParty(staged.party(), selected), mm8::SessionCompatibilityError);
        EXPECT_THROW(mm8::beginSessionRestore(bytes, selected), mm8::SessionCompatibilityError);
        EXPECT_EQ(engine->_mm8SessionRestore, nullptr);
        EXPECT_EQ(mm8SessionBackingGeneration(), generation);
        EXPECT_EQ(engine->_lastLoadedSaveFileName, slot);
        EXPECT_EQ(pParty->playing_time, before->playing_time);
        EXPECT_EQ(pParty->pos, before->pos);
        EXPECT_EQ(pParty->GetGold(), before->GetGold());
        for (size_t index = 0; index < pParty->pCharacters.rosterSize(); ++index) {
            const auto &old = before->pCharacters.rosterAt(index);
            const auto &current = pParty->pCharacters.rosterAt(index);
            EXPECT_EQ(current.mm8Appearance, old.mm8Appearance);
            EXPECT_EQ(current.health, old.health);
            EXPECT_EQ(current.mana, old.mana);
            EXPECT_TRUE(mm8::sameQuestInventorySource(current.inventory, old.inventory));
        }
    });
}

static void openRegisteredCreation(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_NE(dynamic_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get()), nullptr);
    for (int attempt = 0; attempt < mm8::kStartingFaceCount && pParty->pCharacters.rosterAt(0).uCurrentFace != 0; ++attempt) {
        game.pressGuiButton("PartyCreation_FacePrev");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, 0);
}

static void finishRegisteredCreation(EngineController &game) {
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 40 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

GAME_TEST(MM8AppearanceSelection, CreationCyclesRegisteredArtIndependentlyOfExplicitNativeClassesAndRetainsItOnTheFirstMap) {
    RegisteredPaperdollFixture fixture(game);
    openRegisteredCreation(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto initialClass = mm8::characterClassIdentity(hero);
    const int initialFace = hero.uCurrentFace;
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    ASSERT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(hero.uCurrentFace, 0);
    EXPECT_EQ(mm8::characterClassIdentity(hero), initialClass);
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    const auto chosenClass = mm8::characterClassIdentity(hero);
    EXPECT_EQ(chosenClass.nativeShadow, initialClass.nativeShadow + 2);
    EXPECT_FALSE(chosenClass.form);
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    game.pressGuiButton("PartyCreation_Plus0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    const auto stats = hero._stats;
    const Skill skill = hero.GetSkillIdxByOrder(2);
    ASSERT_NE(skill, SKILL_INVALID);
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    EXPECT_EQ(hero.uCurrentFace, initialFace);
    EXPECT_FALSE(hero.mm8Appearance);
    EXPECT_EQ(mm8::characterClassIdentity(hero), chosenClass);
    EXPECT_EQ(hero._stats, stats);
    EXPECT_TRUE(hero.getSkillValue(skill));
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(mm8::characterClassIdentity(hero), chosenClass);
    EXPECT_EQ(hero._stats, stats);
    game.pressGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(mm8::characterClassIdentity(hero), chosenClass);
    finishRegisteredCreation(game);
    const auto &created = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(created.mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(mm8::characterClassIdentity(created), chosenClass);
    EXPECT_EQ(created.uCurrentFace, 0);
    EXPECT_GT(created.inventory.size(), 0);
    game.goToMainMenu();
}

GAME_TEST(MM8AppearanceSelection, EmptyNativeFaceShadowsKeepAValidVoiceAndExplicitClassThroughCreation) {
    for (int shadow : {28, 29}) {
        SCOPED_TRACE(shadow);
        RegisteredPaperdollFixture fixture(game, {.wireFace = shadow});
        openRegisteredCreation(game);
        const auto &hero = pParty->pCharacters.rosterAt(0);
        const auto voice = hero.uVoiceID;
        const auto sex = hero.uSex;
        const auto initialClass = mm8::characterClassIdentity(hero);
        game.pressGuiButton("PartyCreation_FacePrev");
        game.tick();
        ASSERT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
        EXPECT_EQ(hero.uCurrentFace, shadow);
        EXPECT_EQ(hero.uVoiceID, voice);
        EXPECT_EQ(hero.uSex, sex);
        EXPECT_EQ(mm8::characterClassIdentity(hero), initialClass);
        for (int count = 0; count < 7; ++count) {
            game.pressGuiButton("PartyCreation_ClassNext");
            game.tick();
            EXPECT_EQ(hero.uCurrentFace, shadow);
            EXPECT_EQ(hero.uVoiceID, voice);
            EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
        }
        EXPECT_EQ(mm8::characterClassIdentity(hero), initialClass); // Seven explicit native starting classes, no linked shadow lookup.
        finishRegisteredCreation(game);
        const auto &created = pParty->pCharacters.rosterAt(0);
        EXPECT_EQ(created.mm8Appearance, RegisteredPaperdollFixture::choice());
        EXPECT_EQ(created.uCurrentFace, shadow);
        EXPECT_EQ(created.uVoiceID, voice);
        EXPECT_EQ(created.GetSexByVoice(), sex);
        game.goToMainMenu();
    }
}

GAME_TEST(MM8AppearanceSelection, RegisteredBodyKeepsItsFaceSexAndIndependentVoiceThroughCreationAndSaveStaging) {
    RegisteredPaperdollFixture fixture(game, {.wireFace = 1, .templateFace = 1});
    openRegisteredCreation(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto voice = hero.uVoiceID;
    const auto identity = mm8::characterClassIdentity(hero);
    const auto stats = hero._stats;
    ASSERT_EQ(hero.GetSexByVoice(), SEX_MALE);
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    ASSERT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(hero.uCurrentFace, 1);
    EXPECT_EQ(hero.uSex, SEX_FEMALE);
    EXPECT_EQ(hero.uVoiceID, voice);
    EXPECT_EQ(mm8::characterClassIdentity(hero), identity);
    EXPECT_EQ(hero._stats, stats);
    for (const auto &button : {"PartyCreation_VoiceNext", "PartyCreation_VoicePrev"}) {
        game.pressGuiButton(button);
        game.tick();
        EXPECT_EQ(hero.GetSexByVoice(), SEX_FEMALE);
        EXPECT_EQ(hero.uSex, SEX_FEMALE);
        EXPECT_LT(hero.uVoiceID, mm8::kStartingFaceCount);
        game.pressGuiButton("PartyCreation_VoiceDefault");
        game.tick();
        EXPECT_EQ(hero.uVoiceID, voice);
        EXPECT_EQ(hero.uSex, SEX_FEMALE);
        EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    }
    finishRegisteredCreation(game);
    EXPECT_EQ(hero.uSex, SEX_FEMALE);
    EXPECT_EQ(hero.uVoiceID, voice);
    game.runGameRoutine([&] {
        const auto &resources = engine->_mm8SessionResources->view();
        const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
        const auto maps = captureMM8MapDeltas(pParty->GetPlayingTime());
        const auto dates = snapshotMM8DateSchedule();
        const auto &map = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
        const MM8FreshSessionSource source{*pParty, *gameTimer, *pActiveOverlayList, *pNPCStats, rng, maps,
            engine->_globalEventMap, engine->_localEventMap, map, "Body and voice", dates};
        EXPECT_NO_THROW({
            const auto packet = captureMM8FreshSession(source, resources);
            Blob bytes;
            serialize(packet, &bytes);
            const MM8StagedSession staged(bytes, resources);
            const auto &retained = staged.party().pCharacters.rosterAt(0);
            EXPECT_EQ(retained.uCurrentFace, 1);
            EXPECT_EQ(retained.uSex, SEX_FEMALE);
            EXPECT_EQ(retained.uVoiceID, voice);
            EXPECT_EQ(retained.mm8Appearance, RegisteredPaperdollFixture::choice());
            EXPECT_EQ(mm8::characterClassIdentity(retained), identity);
            EXPECT_EQ(retained._stats, hero._stats);
        });
    });
}

GAME_TEST(MM8AppearanceSelection, AClippedCandidateKeepsTheOriginalCharacterPreviewAndCyclePosition) {
    RegisteredPaperdollFixture fixture(game, {.clippedFreeArm = true});
    openRegisteredCreation(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = std::make_unique<Character>(hero);
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    EXPECT_FALSE(hero.mm8Appearance);
    EXPECT_EQ(hero.uCurrentFace, before->uCurrentFace);
    EXPECT_EQ(hero.classType, before->classType);
    EXPECT_EQ(hero._stats, before->_stats);
    EXPECT_EQ(hero.health, before->health);
    EXPECT_EQ(hero.mana, before->mana);
    EXPECT_TRUE(mm8::sameQuestInventorySource(hero.inventory, before->inventory));
    game.pressGuiButton("PartyCreation_FaceNext");
    game.tick();
    EXPECT_EQ(hero.uCurrentFace, 1);
    EXPECT_FALSE(hero.mm8Appearance);
    game.goToMainMenu();
}

GAME_TEST(MM8AppearanceSelection, ReplacementProviderCannotApplyQueuedAppearanceChoicesOrFinishTheOldWindow) {
    RegisteredPaperdollFixture fixture(game);
    openRegisteredCreation(game);
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = std::make_unique<Character>(hero);
    auto replacement = registeredPaperdollBundle(*engine->_mm8SessionResources->view().appearances);
    engine->_mm8SessionResources = std::move(replacement);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_PlayerCreation_FacePrev, 0, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MM8CreationClass, 1, 0);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_PlayerCreationClickOK, 0, 0);
    game.tick();
    EXPECT_FALSE(hero.mm8Appearance);
    EXPECT_EQ(hero.uCurrentFace, before->uCurrentFace);
    EXPECT_EQ(hero.classType, before->classType);
    EXPECT_EQ(hero._stats, before->_stats);
    EXPECT_FALSE(static_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get())->completeCreation());
    game.goToMainMenu();
}

static Pointi selectRegisteredInnMember(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    EXPECT_NE(dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get()), nullptr);
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 4);
    const auto row = std::ranges::find_if(window_SpeakInHouse->vButtons, [](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == "Registered model fixture";
    });
    if (row == window_SpeakInHouse->vButtons.end())
        throw Exception("Registered retained Inn member has no ordinary offer");
    const Pointi position = (*row)->rect.topLeft();
    const std::string id = (*row)->id;
    game.pressGuiButton(id);
    game.tick();
    return position;
}

GAME_TEST(MM8AppearanceSelection, NativeInnUsesTheOriginalOneBasedBustBindingForEverySuppliedFace) {
    const auto &exe = mm8::executable();
    EXPECT_EQ(exe.u8(0x4CAC92), 0x40); // incl eax after loading the stored native face.
    EXPECT_EQ(exe.string(exe.u32(0x4CAC95)), std::optional<std::string>("npc29%02d"));
    EXPECT_EQ(mm8NativeInnBustName(0), "npc2901");
    EXPECT_EQ(mm8NativeInnBustName(20), "npc2921");
    for (int face = 0; face < mm8::kClassFaceCount; ++face) {
        auto *image = assets->getMM8PaperdollIcon(mm8NativeInnBustName(face), false);
        EXPECT_TRUE(image->rgba());
        EXPECT_GT(image->width(), 0);
        EXPECT_GT(image->height(), 0);
    }
    EXPECT_THROW((void)mm8NativeInnBustName(-1), Exception);
    EXPECT_THROW((void)mm8NativeInnBustName(mm8::kPortraitCount), Exception);
}

static void checkRegisteredInnPaperdoll(const std::vector<DrawnQuad> &drawn) {
    const Character &retained = pParty->pCharacters.rosterAt(49);
    ASSERT_EQ(retained.mm8Appearance, RegisteredPaperdollFixture::choice());
    ASSERT_TRUE(pParty->hasActiveCharacter());
    const auto &catalog = *engine->_mm8SessionResources->view().appearances;
    const auto *definition = catalog.resolve({retained.uCurrentFace, retained.mm8Appearance->appearance});
    ASSERT_NE(definition, nullptr);
    ASSERT_EQ(definition->model, RegisteredPaperdollFixture::choice().model);
    std::vector<mm8::AppearanceEquippedItem> equipment;
    for (ItemSlot slot : allItemSlots())
        if (const auto entry = retained.inventory.entry(slot))
            equipment.push_back({slot, std::to_underlying(entry->itemId), entry.index(), entry->type()});
    const auto scene = mm8::makeAppearanceScene(catalog, definition->identity, definition->model, equipment, false);
    ASSERT_EQ(scene.selection, RegisteredPaperdollFixture::choice());
    const auto projected = mm8::rasterizeAppearanceScene(scene, [](int nativeItem) -> const RgbaImage & {
        return assets->getMM8PaperdollIcon(pItemTable->items[static_cast<ItemId>(nativeItem)].iconName, false)->rgba();
    });
    const auto *frame = prepareMM8AppearancePaperdoll(retained, false);
    ASSERT_NE(frame, nullptr);
    ASSERT_EQ(frame->layers.size(), projected.layers.size());
    EXPECT_EQ(mm8PaperdollViewport, Recti(467, 23, 173, 344));
    GraphicsImage *background = render->solidFillTexture();
    ASSERT_NE(background, nullptr);
    ASSERT_EQ(background->rgba().size(), Sizei(1, 1));
    EXPECT_EQ(background->rgba()[0][0], colorTable.White);
    std::vector<DrawnQuad> expected{{background->name(), {467, 23}, Color(24, 29, 27)}};
    std::set<int> owners;
    int bodyLayers = 0;
    for (size_t index = 0; index < projected.layers.size(); ++index) {
        const auto &source = projected.layers[index];
        const auto &layer = frame->layers[index];
        ASSERT_NE(layer.image, nullptr);
        EXPECT_EQ(layer.position, source.position);
        EXPECT_EQ(layer.inventoryIndex, source.inventoryIndex);
        const RgbaImage &pixels = projected.images.at(source.imageIndex);
        EXPECT_EQ(layer.image->rgba().size(), pixels.size());
        EXPECT_TRUE(std::ranges::equal(layer.image->rgba().pixels(), pixels.pixels()));
        const Pointi position = Pointi(467, 23) + source.position; // Native upper figure viewport, independent of Inn card bounds.
        EXPECT_TRUE(Recti(467, 23, 173, 344).contains(Recti(position, pixels.size())));
        ASSERT_TRUE(layer.image->name().empty()); // Registered projected tiles are detached images, not native face-shadow aliases.
        expected.push_back({layer.image->name(), position});
        if (layer.inventoryIndex < 0)
            ++bodyLayers;
        else
            owners.insert(layer.inventoryIndex);
    }
    EXPECT_GE(bodyLayers, 3); // Full articulated body and arms, rather than another 63x73 bust.
    for (ItemSlot slot : {ITEM_SLOT_ARMOUR, ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND}) {
        const auto entry = retained.inventory.entry(slot);
        ASSERT_TRUE(entry);
        EXPECT_TRUE(owners.contains(entry.index())) << std::to_underlying(slot);
    }
    std::vector<DrawnQuad> actual;
    for (const auto &quad : drawn)
        if (quad.texture.empty() && Recti(467, 23, 173, 344).contains(quad.position))
            actual.push_back(quad);
    EXPECT_EQ(actual, expected);
}

GAME_TEST(MM8AppearanceSelection, RetainedInnCardsAndFullPaperdollUseRegisteredBindingsAcrossDismissAndRehire) {
    RegisteredPaperdollFixture fixture(game);
    fixture.select();
    const Character before = pParty->pCharacters[4];
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    const Pointi card = selectRegisteredInnMember(game);
    ASSERT_FALSE(pParty->activeCharacter().mm8Appearance); // The selected retained model must differ from the active native hero.
    ASSERT_GT(quads.size(), 0u);
    EXPECT_TRUE(quads.back().contains(DrawnQuad{"", card}));
    const std::vector<DrawnQuad> drawn(quads.back().begin(), quads.back().end());
    game.runGameRoutine([&] { ASSERT_NO_FATAL_FAILURE(checkRegisteredInnPaperdoll(drawn)); });
    const auto &retained = pParty->pCharacters.rosterAt(49);
    EXPECT_EQ(retained.mm8Appearance, RegisteredPaperdollFixture::choice());
    auto *bust = registeredMM8InnBust(retained);
    ASSERT_NE(bust, nullptr);
    EXPECT_EQ(bust->size(), Sizei(63, 73));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5);
    EXPECT_EQ(pParty->pCharacters[4].mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(registeredMM8InnBust(pParty->pCharacters[4]), bust);
    EXPECT_EQ(pParty->pCharacters[4].uCurrentFace, 0);
    EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[4].inventory, before.inventory));
    EXPECT_EQ(pParty->pCharacters[4].classType, before.classType);
    game.pressGuiButton("Game_Character5");
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    const std::vector<DrawnQuad> rehired(quads.back().begin(), quads.back().end());
    game.runGameRoutine([&] { ASSERT_NO_FATAL_FAILURE(checkRegisteredInnPaperdoll(rehired)); });
    game.pressGuiButton("MM8Inn_Exit");
    game.tick(2);
}

GAME_TEST(MM8Paperdoll, DISABLED_RegisteredCreationAndInnCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_APPEARANCE_SURFACES_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string creation = std::string(stem) + "-creation.png";
    const std::string inn = std::string(stem) + "-inn.png";
    ASSERT_TRUE(isOffscreenCapturePath(creation.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(inn.c_str()));
    auto quads = tapes.hudQuads();
    test.startTaping();
    {
        RegisteredPaperdollFixture fixture(game);
        openRegisteredCreation(game);
        game.pressGuiButton("PartyCreation_FacePrev");
        game.tick();
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).mm8Appearance, RegisteredPaperdollFixture::choice());
        writeOffscreenCapture(creation.c_str(), drawOffscreenGameFrame(game, true));
        game.goToMainMenu();
    }
    {
        RegisteredPaperdollFixture fixture(game);
        fixture.select();
        const Pointi card = selectRegisteredInnMember(game);
        ASSERT_FALSE(pParty->activeCharacter().mm8Appearance);
        ASSERT_GT(quads.size(), 0u);
        EXPECT_TRUE(quads.back().contains(DrawnQuad{"", card}));
        const std::vector<DrawnQuad> drawn(quads.back().begin(), quads.back().end());
        game.runGameRoutine([&] { ASSERT_NO_FATAL_FAILURE(checkRegisteredInnPaperdoll(drawn)); });
        writeOffscreenCapture(inn.c_str(), drawOffscreenGameFrame(game, true));
        game.pressGuiButton("MM8Inn_Exit");
        game.tick(2);
    }
    test.stopTaping();
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8Paperdoll, DISABLED_RegisteredEquipmentCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_EQUIPMENT_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string body = std::string(stem) + "-body.png";
    const std::string detail = std::string(stem) + "-detail.png";
    ASSERT_TRUE(isOffscreenCapturePath(body.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(detail.c_str()));
    RegisteredPaperdollFixture fixture(game, {.ringThumbnail = true, .wireFace = 20, .templateFace = 0, .distinctRingTargets = true});
    fixture.select();
    auto &hero = pParty->pCharacters[4];
    for (ItemType type : {ITEM_TYPE_HELMET, ITEM_TYPE_BOOTS}) {
        pParty->setHoldingItem(registeredHeldEquipment(hero, paperdollItemType(type)));
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_HELMET));
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_BOOTS));
    writeOffscreenCapture(body.c_str(), drawOffscreenGameFrame(game, true));
    game.pressAndReleaseButton(BUTTON_LEFT, {610, 310});
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    pParty->setHoldingItem(registeredHeldEquipment(hero, paperdollItemType(ITEM_TYPE_RING)));
    game.pressAndReleaseButton(BUTTON_LEFT, mm8PaperdollViewport.topLeft() + Pointi(111, 221));
    game.tick();
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_RING6));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    writeOffscreenCapture(detail.c_str(), drawOffscreenGameFrame(game, true));
    EXPECT_EQ(hero.uCurrentFace, 20);
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8Paperdoll, DISABLED_RegisteredAppearanceCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_REGISTERED_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string before = std::string(stem) + "-native.png";
    const std::string after = std::string(stem) + "-registered.png";
    ASSERT_TRUE(isOffscreenCapturePath(before.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(after.c_str()));
    RegisteredPaperdollFixture fixture(game);
    const int count = pParty->pCharacters[4].inventory.size();
    writeOffscreenCapture(before.c_str(), drawOffscreenGameFrame(game, true));
    fixture.select();
    writeOffscreenCapture(after.c_str(), drawOffscreenGameFrame(game, true));
    EXPECT_EQ(pParty->pCharacters[4].uCurrentFace, 0);
    EXPECT_EQ(pParty->pCharacters[4].inventory.size(), count);
    EXPECT_EQ(pParty->pCharacters[4].mm8Appearance, RegisteredPaperdollFixture::choice());
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8Paperdoll, FifthCharacterAndAllThirtyFacesUseOrdinaryInventoryInput) {
    createPaperdollHero(game);
    fillPaperdollParty();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    openPaperdollInventory(game);
    EXPECT_EQ(pCharacterScreen_InventoryBtn->rect.topLeft(), Pointi(191, 340));
    EXPECT_EQ(pCharacterScreen_InventoryBtn->rect.size(), Sizei(75, 26));
    for (int slot = 0; slot < 5; ++slot) {
        game.pressGuiButton(fmt::format("Game_Character{}", slot + 1));
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), slot);
    }
    Character &fifth = pParty->pCharacters[4];
    for (int face = 0; face < 30; ++face) {
        SCOPED_TRACE(face);
        fifth.uCurrentFace = face;
        game.tick();
        EXPECT_EQ(fifth.uCurrentFace, face);
        const auto layers = makeMM8PaperdollLayers(fifth, false);
        if (face < 28) {
            ASSERT_FALSE(layers.empty());
            EXPECT_EQ(layers.front().image, mm8PaperdollFaces()[face].background);
        } else {
            for (const auto &layer : layers)
                EXPECT_GE(layer.inventoryIndex, 0); // No room decoration can look like an equipped owner.
        }
        EXPECT_EQ(mm8PaperdollFaces()[face].suppliedBody, face < 28);
        for (const auto &layer : layers) {
            auto *image = assets->getMM8PaperdollIcon(layer.image, layer.rotateOffhand,
                face >= 28 && layer.inventoryIndex >= 0);
            ASSERT_GT(image->width(), 0) << layer.image;
            ASSERT_GT(image->height(), 0) << layer.image;
            EXPECT_TRUE(static_cast<bool>(image->rgba())) << layer.image;
        }
    }
    fifth.uCurrentFace = 30;
    EXPECT_THROW(makeMM8PaperdollLayers(fifth, false), Exception); // No silent alias of an unregistered appearance.
    fifth.uCurrentFace = 0;
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_SKILLS);
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_AWARDS);
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.pressGuiButton("CharacterWindow_Exit");
    game.tick(2); // The pressed-button frame queues Escape; the next frame processes that single click.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);

    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    openPaperdollInventory(game);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    fifth.uCurrentFace = 29;
    game.tick();
    EXPECT_EQ(pCharacterScreen_DetalizBtn->rect, Recti());
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME); // Hidden jewelry state must not consume the keyboard Escape.
}

GAME_TEST(MM8Paperdoll, NativeFittedArmorAndRotatedOffhandRemainClickableOnTheFifthMember) {
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &fifth = pParty->pCharacters[4];
    fifth.inventory.clear();
    fifth.uCurrentFace = 20;
    const auto armor = equipPaperdollItem(&fifth, ITEM_SLOT_ARMOUR, paperdollItem("item084"));
    const auto main = equipPaperdollItem(&fifth, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED));
    const auto off = equipPaperdollItem(&fifth, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED));
    ASSERT_TRUE(armor);
    ASSERT_TRUE(main);
    ASSERT_TRUE(off);
    const int armorIndex = armor.index();
    const int offIndex = off.index();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    const auto layers = makeMM8PaperdollLayers(fifth, false);
    const auto fitted = std::ranges::find(layers, "item084v3", &MM8PaperdollLayer::image);
    ASSERT_NE(fitted, layers.end());
    EXPECT_EQ(fitted->position, Pointi(511, 131)); // Native Minotaur fit(44,108), origin(467,23).
    EXPECT_EQ(fitted->inventoryIndex, armorIndex);
    const auto rotated = std::ranges::find(layers, true, &MM8PaperdollLayer::rotateOffhand);
    ASSERT_NE(rotated, layers.end());
    EXPECT_EQ(rotated->inventoryIndex, offIndex);
    const auto source = assets->getIcon(rotated->image)->rgba().size();
    auto *image = assets->getMM8PaperdollIcon(rotated->image, true);
    EXPECT_EQ(image->size(), Sizei(source.h, source.w));
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(offIndex));
    game.tick();
    EXPECT_FALSE(fifth.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(pParty->pPickedItem.itemId, main->itemId);
    pParty->takeHoldingItem();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(armorIndex));
    game.tick();
    EXPECT_FALSE(fifth.inventory.entry(ITEM_SLOT_ARMOUR));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    // Ordinary body click equips the held armor again, retaining the physical native item owner.
    const ItemId id = pParty->pPickedItem.itemId;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    ASSERT_TRUE(fifth.inventory.entry(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(fifth.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, id);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

GAME_TEST(MM8Paperdoll, UnavailableBodyArtPreservesFaceAndExposesEveryEquippedOwner) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const auto armor = equipPaperdollItem(&hero, ITEM_SLOT_ARMOUR, paperdollItem("item084"));
    const auto ring = equipPaperdollItem(&hero, ITEM_SLOT_RING1, paperdollItemType(ITEM_TYPE_RING));
    ASSERT_TRUE(armor);
    ASSERT_TRUE(ring);
    const int ringIndex = ring.index();
    const ItemId ringId = ring->itemId;
    hero.uCurrentFace = 28;
    GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
    auto quads = tapes.hudQuads();
    auto text = tapes.drawnTexts();
    test.startTaping();
    game.tick();
    EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{"pending", mm8HudPortraitPosition(0)}));
    openPaperdollInventory(game);
    for (int face : {28, 29}) {
        hero.uCurrentFace = face;
        game.tick();
        const auto layers = makeMM8PaperdollLayers(hero, false);
        EXPECT_EQ(layers.size(), 2); // Exactly the two current owners; the neutral panel has no fabricated body art.
        for (const auto &layer : layers) {
            auto *thumbnail = assets->getMM8PaperdollIcon(layer.image, false, true);
            EXPECT_LE(thumbnail->width(), 32);
            EXPECT_LE(thumbnail->height(), 32);
            EXPECT_EQ(thumbnail->rgba().size(), thumbnail->size());
            // Entire cells remain removable, including transparent pixels around thin weapons and small rings.
            EXPECT_EQ(equipmentHitMap.query(layer.position - Pointi(16, 16), -1), layer.inventoryIndex);
        }
        EXPECT_EQ(pCharacterScreen_DetalizBtn->rect, Recti()); // All equipment is already exposed in this fallback.
        EXPECT_EQ(hero.uCurrentFace, face);
        EXPECT_EQ(equipmentHitMap.query(paperdollHit(armor.index()), -1), armor.index());
        EXPECT_EQ(equipmentHitMap.query(paperdollHit(ringIndex), -1), ringIndex);
    }
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [](const DrawnText &line) {
        return line.text == "Paperdoll unavailable";
    }));
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(ringIndex));
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(pParty->pPickedItem.itemId, ringId);
    EXPECT_EQ(hero.uCurrentFace, 29);
}

GAME_TEST(MM8Paperdoll, MagnifierAndMissingArtIndicatorSkipNativeBackgroundWithoutDiscardingForeground) {
    createPaperdollHero(game);
    for (const char *name : {"magnif-b", "pending"}) {
        SCOPED_TRACE(name);
        const LodImage raw = engine->resources()->rawIcon(name);
        const RgbaImage &rgba = assets->getMM8PaperdollIcon(name, false)->rgba();
        ASSERT_EQ(raw.image.size(), rgba.size());
        int transparent = 0;
        int visible = 0;
        for (int y = 0; y < rgba.height(); ++y)
            for (int x = 0; x < rgba.width(); ++x) {
                const Color original = raw.palette.colors[raw.image[y][x]];
                const bool background = std::string_view(name) == "pending" ? original == Color(0, 252, 252) : raw.image[y][x] == 0;
                if (background) {
                    EXPECT_EQ(rgba[y][x].a, 0);
                    ++transparent;
                } else {
                    EXPECT_EQ(rgba[y][x], original);
                    ++visible;
                }
            }
        EXPECT_GT(transparent, 0);
        EXPECT_GT(visible, 0);
    }
}

GAME_TEST(MM8Paperdoll, DragonJewelryUsesNativeCenteredArtAndRectangleHits) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uCurrentFace = 24;
    const auto ring = equipPaperdollItem(&hero, ITEM_SLOT_RING1, paperdollItemType(ITEM_TYPE_RING));
    const auto amulet = equipPaperdollItem(&hero, ITEM_SLOT_AMULET, paperdollItemType(ITEM_TYPE_AMULET));
    ASSERT_TRUE(ring);
    ASSERT_TRUE(amulet);
    const ItemId amuletId = amulet->itemId;
    const int amuletIndex = amulet.index();
    openPaperdollInventory(game);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    EXPECT_EQ(pCharacterScreen_DetalizBtn->rect.topLeft(), Pointi(600, 300));
    EXPECT_EQ(equipmentHitMap.query({509, 131}, -1), amuletIndex);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(509, 131));
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_AMULET));
    EXPECT_EQ(pParty->pPickedItem.itemId, amuletId);
    EXPECT_EQ(hero.uCurrentFace, 24);
}

GAME_TEST(MM8Paperdoll, RectangularJewelryAndTransparentLayersKeepTopmostClickOwnership) {
    auto image = GraphicsImage::Create(RgbaImage::solid(colorTable.White, 3, 3));
    image->rgba()[1][1] = Color();
    HitMap<int> hits;
    hits.addRect({10, 10, 3, 3}, 7);
    hits.add({10, 10}, image.get(), 9);
    EXPECT_EQ(hits.query({10, 10}, -1), 9);
    EXPECT_EQ(hits.query({11, 11}, -1), 7); // Transparent upper clothing does not steal the jewelry rectangle.
    hits.addRect({11, 11, 1, 1}, 12);
    EXPECT_EQ(hits.query({11, 11}, -1), 12);
    hits.addRect({11, 11, 0, 1}, 13);
    hits.addRect({11, 11, 1, -1}, 14);
    EXPECT_EQ(hits.query({11, 11}, -1), 12);
    EXPECT_EQ(hits.query({13, 12}, -1), -1);
    hits.clear();
    EXPECT_EQ(hits.query({11, 11}, -1), -1);
}

static std::string paperdollItemBytes(const Item &item) {
    const MM8ItemRecord raw = captureMM8WorldItem(item, mm8::liveInventoryContext());
    return {reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size()};
}

GAME_TEST(MM8Paperdoll, NativeKnightArtifactUsesClassGateAndKeepsRejectedCursorOwner) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.classType = CLASS_MM8_KNIGHT; // Explicit native-class fixture, independent of the creation portrait's class.
    hero.uCurrentFace = 0;
    pParty->alignment = PartyAlignment_Neutral;
    Item artifact;
    mm8::setItemIdIntoNull(&artifact, static_cast<ItemId>(515), std::to_underlying(ITEM_IDENTIFIED));
    if (mm8::nativeSkill(artifact.skill()))
        hero.setSkillValue(artifact.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    artifact.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 197);
    const auto slot = mm8::equipSlot(artifact.type());
    ASSERT_TRUE(slot.has_value());
    openPaperdollInventory(game);
    pParty->setHoldingItem(artifact);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    ASSERT_TRUE(hero.inventory.entry(*slot));
    EXPECT_EQ(hero.inventory.entry(*slot)->itemId, artifact.itemId);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    Item rejected = hero.inventory.take(hero.inventory.entry(*slot));
    pParty->setHoldingItem(rejected);
    hero.classType = CLASS_MM8_CLERIC;
    if (mm8::nativeSkill(rejected.skill()))
        hero.setSkillValue(rejected.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const std::string before = paperdollItemBytes(pParty->pPickedItem);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    EXPECT_EQ(hero.inventory.size(), 0);
    ASSERT_EQ(pParty->pPickedItem.itemId, artifact.itemId);
    EXPECT_EQ(paperdollItemBytes(pParty->pPickedItem), before);
}

GAME_TEST(MM8Paperdoll, NativeBodyRestrictionsRefuseMinotaurHeadFeetAndDragonWeaponsWithoutConsumingCursor) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    openPaperdollInventory(game);
    struct Case { int face; Class cls; ItemType type; };
    const std::array<Case, 3> cases = {{{20, CLASS_MM8_MINOTAUR, ITEM_TYPE_HELMET},
        {21, CLASS_MM8_MINOTAUR, ITEM_TYPE_BOOTS}, {24, CLASS_MM8_DRAGON, ITEM_TYPE_SINGLE_HANDED}}};
    for (const Case &testCase : cases) {
        hero.uCurrentFace = testCase.face;
        hero.classType = testCase.cls;
        Item item;
        mm8::setItemIdIntoNull(&item, paperdollItemType(testCase.type), std::to_underlying(ITEM_IDENTIFIED));
        if (mm8::nativeSkill(item.skill()))
            hero.setSkillValue(item.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 198);
        pParty->setHoldingItem(item);
        const std::string before = paperdollItemBytes(pParty->pPickedItem);
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
        game.tick();
        EXPECT_EQ(hero.inventory.size(), 0);
        ASSERT_EQ(pParty->pPickedItem.itemId, item.itemId);
        EXPECT_EQ(paperdollItemBytes(pParty->pPickedItem), before);
        pParty->takeHoldingItem();
    }
}

GAME_TEST(MM8Paperdoll, LeftEdgeOfTheDollTakesAHeldRing) {
    // The leftmost eight figure columns ignored clicks and left held rings on the cursor.
    createPaperdollHero(game);
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    const ItemId ringId = paperdollItemType(ITEM_TYPE_RING);
    Item ring;
    mm8::setItemIdIntoNull(&ring, ringId, std::to_underlying(ITEM_IDENTIFIED));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto rings = charTapes.custom(0, [](const Character &character) {
        int result = 0;
        for (ItemSlot slot : allRingSlots())
            result += static_cast<bool>(character.inventory.entry(slot));
        return result;
    });
    test.startTaping();
    game.tick();
    ASSERT_EQ(rings.front(), 0);
    struct Boundary { int x; int equipped; };
    for (const Boundary row : {Boundary{466, 0}, Boundary{467, 1}, Boundary{468, 2}, Boundary{475, 3}}) {
        SCOPED_TRACE(row.x);
        pParty->setHoldingItem(ring); // A held ordinary ring is the acquisition fixture for each input.
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(row.x, 200));
        game.tick();
        EXPECT_EQ(held.back(), row.x == 466 ? ringId : ITEM_NULL);
        EXPECT_EQ(rings.back(), row.equipped);
    }
    EXPECT_EQ(rings, tape(0, 1, 2, 3));
    EXPECT_EQ(held, tape(ITEM_NULL, ringId, ITEM_NULL, ringId, ITEM_NULL, ringId, ITEM_NULL));
}

static void prepareNativeSkillFixture(Character *character, Skill skill, int rank) {
    // Synthetic learned-state fixture, using an actual native class that can train this skill through Expert.
    const int native = *mm8::nativeSkill(skill);
    int matchingClass = -1;
    for (int index = 0; index < mm8::kClassCount; ++index)
        if (mm8::classRules().masteryCaps[index][native] >= std::to_underlying(MASTERY_EXPERT)) {
            matchingClass = index;
            break;
        }
    ASSERT_GE(matchingClass, 0);
    character->classType = *mm8::engineClass(matchingClass);
    for (int index = 0; index < 39; ++index)
        character->setSkillValue(*mm8::engineSkill(index), CombinedSkillValue::none());
    character->setSkillValue(skill, CombinedSkillValue(rank, MASTERY_EXPERT));
    character->uSkillPoints = 1000;
}

GAME_TEST(MM8CharacterSkills, NativeGroupOrderCoversThirtyEightAndPreservesLegacyGroups) {
    std::set<Skill> seen;
    const std::array<int, 4> counts = {9, 12, 5, 12};
    int groupIndex = 0;
    for (CharacterSkillGroup group : {CharacterSkillGroup::Weapons, CharacterSkillGroup::Magic,
                                     CharacterSkillGroup::Armor, CharacterSkillGroup::Misc}) {
        const auto native = characterSkillGroup(GameTitle::MM8, group);
        EXPECT_EQ(native.size(), counts[groupIndex++]);
        for (Skill skill : native) {
            EXPECT_TRUE(mm8::nativeSkill(skill).has_value());
            EXPECT_TRUE(seen.insert(skill).second);
            EXPECT_EQ(mm8SkillPurchaseLimit(skill), 60);
        }
        const auto mm6 = characterSkillGroup(GameTitle::MM6, group);
        const auto mm7 = characterSkillGroup(GameTitle::MM7, group);
        EXPECT_TRUE(std::ranges::equal(mm6, mm7));
        EXPECT_FALSE(std::ranges::contains(mm6, SKILL_DARK_ELF_ABILITY));
        EXPECT_FALSE(std::ranges::contains(mm7, SKILL_REGENERATION));
    }
    EXPECT_EQ(seen.size(), 38u);
    EXPECT_FALSE(seen.contains(SKILL_STEALING));
    const auto magic = characterSkillGroup(GameTitle::MM8, CharacterSkillGroup::Magic);
    ASSERT_EQ(magic.size(), 12u);
    EXPECT_EQ(magic[9], SKILL_DARK_ELF_ABILITY);
    EXPECT_EQ(magic[10], SKILL_VAMPIRE_ABILITY);
    EXPECT_EQ(magic[11], SKILL_DRAGON_ABILITY);
    const auto misc = characterSkillGroup(GameTitle::MM8, CharacterSkillGroup::Misc);
    ASSERT_EQ(misc.size(), 12u);
    EXPECT_EQ(misc[10], SKILL_REGENERATION);
    EXPECT_EQ(mm8SkillPurchaseLimit(SKILL_STEALING), 0);
    EXPECT_EQ(mm8SkillPurchaseLimit(SKILL_MISC), 0);
    EXPECT_EQ(mm8SkillPurchaseLimit(SKILL_INVALID), 0);
    EXPECT_EQ(CombinedSkillValue(63, MASTERY_EXPERT).level(), 63); // Purchase caps do not narrow native save storage.
}

GAME_TEST(MM8CharacterSkills, FourNativeRowsBuyTheNextRankAndShowLocalizedHoverDescriptions) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    openPaperdollInventory(game);
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    test.startTaping();
    for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION}) {
        SCOPED_TRACE(std::to_underlying(skill));
        prepareNativeSkillFixture(&hero, skill, 2);
        const std::string id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        ASSERT_TRUE(isCurrentMM8SkillScreenRow(std::to_underlying(skill)));
        game.hoverGuiButton(id);
        game.tick();
        const auto found = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, id, &GUIButton::id);
        ASSERT_NE(found, pGUIWindow_CurrentMenu->vButtons.end());
        const Pointi hover = (*found)->rect.center();
        game.pressButton(BUTTON_RIGHT, hover);
        game.tick();
        const std::string &name = localization->skillName(skill);
        const std::string &description = localization->skillDescription(skill);
        ASSERT_FALSE(name.empty());
        ASSERT_FALSE(description.empty());
        EXPECT_TRUE(std::ranges::any_of(titles.flatten(), [&](const DrawnLine &line) {
            return line.text.find(name) != std::string::npos;
        }));
        EXPECT_TRUE(std::ranges::any_of(text.flatten(), [&](const DrawnText &line) {
            return line.text.find(description.substr(0, 12)) != std::string::npos;
        }));
        game.releaseButton(BUTTON_RIGHT, hover);
        game.tick();
        game.pressGuiButton(id);
        game.tick();
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(3, MASTERY_EXPERT));
        EXPECT_EQ(hero.uSkillPoints, 997u);
        hero.uSkillPoints = 0;
        game.pressGuiButton(id);
        game.tick();
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(3, MASTERY_EXPERT));
        EXPECT_EQ(hero.uSkillPoints, 0u);
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
    }
}

GAME_TEST(MM8CharacterSkills, RankCapAndStaleOrOversizedMessagesRefuseBeforeMutation) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    openPaperdollInventory(game);
    for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION}) {
        SCOPED_TRACE(std::to_underlying(skill));
        prepareNativeSkillFixture(&hero, skill, 59);
        const std::string id = fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill));
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        game.pressGuiButton(id);
        game.tick();
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(60, MASTERY_EXPERT));
        EXPECT_EQ(hero.uSkillPoints, 940u);
        for (int rank : {60, 63}) {
            hero.setSkillValue(skill, CombinedSkillValue(rank, MASTERY_EXPERT));
            game.hoverGuiButton(id);
            game.tick(); // Includes the ordinary permanent-status hover path, formerly a legacy-cap out-of-bounds read.
            game.pressGuiButton(id);
            game.tick();
            EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(rank, MASTERY_EXPERT));
            EXPECT_EQ(hero.getActualSkillValue(skill), CombinedSkillValue(mm8::kSkillLevelCap, MASTERY_EXPERT));
            EXPECT_EQ(hero.uSkillPoints, 940u);
        }
        for (unsigned int parameter : {std::numeric_limits<unsigned int>::max(), 255u,
                256u + static_cast<unsigned int>(skill), static_cast<unsigned int>(SKILL_DIPLOMACY),
                static_cast<unsigned int>(SKILL_CLUB), static_cast<unsigned int>(SKILL_MISC),
                static_cast<unsigned int>(SKILL_STEALING)}) {
            EXPECT_FALSE(isCurrentMM8SkillScreenRow(parameter));
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_SkillUp, parameter, 0);
            game.tick();
            EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(63, MASTERY_EXPERT));
            EXPECT_EQ(hero.uSkillPoints, 940u);
        }
        GUIButton *stale = pGUIWindow_CurrentMenu->CreateButton("Synthetic_OversizedSkill", {300, 250}, {100, 20},
            BUTTON_TYPE_SKILLS, 0x807F, UIMSG_SkillUp, 256u + static_cast<unsigned int>(skill));
        game.hoverGuiButton("Synthetic_OversizedSkill");
        game.pressButton(BUTTON_RIGHT, Pointi(320, 260));
        game.tick(); // Both normal status and right-click description paths must reject before narrowing the parameter.
        game.releaseButton(BUTTON_RIGHT, Pointi(320, 260));
        game.tick();
        game.pressGuiButton("Synthetic_OversizedSkill");
        game.tick();
        EXPECT_EQ(hero.uSkillPoints, 940u);
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(63, MASTERY_EXPERT));
        stale->Release();
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_SkillUp, std::to_underlying(skill), 0);
        game.tick();
        EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue(63, MASTERY_EXPERT));
        EXPECT_EQ(hero.uSkillPoints, 940u);
    }
    pParty->setActiveCharacterIndex(-1);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_SkillUp, std::to_underlying(SKILL_REGENERATION), 0);
    game.tick(); // An absent active member must refuse before activeCharacter() asserts.
    EXPECT_EQ(hero.uSkillPoints, 940u);
    pParty->setActiveCharacterIndex(0);
}

static void assertAppearanceContract(const Character &character, bool rings) {
    const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, {"test:render-model", 1}, character.uCurrentFace, *pItemTable);
    std::set<std::tuple<int, std::string, std::string>> keys;
    for (const auto &key : contract.equipment) {
        EXPECT_TRUE(keys.emplace(key.nativeItem, key.pose, key.part).second);
        EXPECT_TRUE(std::ranges::find(contract.poses, key.pose) != contract.poses.end());
        EXPECT_TRUE(mm8::canWearByAppearance(character.uCurrentFace, pItemTable->items[static_cast<ItemId>(key.nativeItem)].type));
    }
    for (const auto &key : contract.mayHide) {
        EXPECT_TRUE(keys.contains({key.nativeItem, key.pose, key.part}));
        EXPECT_TRUE(std::ranges::any_of(contract.equipment, [&](const auto &other) {
            return other.nativeItem == key.nativeItem && std::ranges::find(contract.mayHide, other) == contract.mayHide.end();
        }));
    }
    for (const auto &layer : makeMM8PaperdollLayers(character, rings)) {
        if (layer.inventoryIndex >= 0) {
            ASSERT_TRUE(layer.appearanceFit);
            EXPECT_TRUE(layer.appearancePose.empty());
            EXPECT_EQ(layer.appearanceFit->nativeItem, std::to_underlying(character.inventory.entry(layer.inventoryIndex)->itemId));
            EXPECT_TRUE(keys.contains({layer.appearanceFit->nativeItem, layer.appearanceFit->pose, layer.appearanceFit->part}));
            EXPECT_TRUE(std::ranges::find(contract.mayHide, *layer.appearanceFit) == contract.mayHide.end());
        } else if (!layer.appearancePose.empty()) {
            EXPECT_TRUE(std::ranges::find(contract.poses, layer.appearancePose) != contract.poses.end());
        } else {
            EXPECT_EQ(layer.image, "magnif-b"); // Common screen control is not model artwork.
        }
    }
}

GAME_TEST(MM8Paperdoll, SelectedNativeContractsCoverEveryFaceItemAndActualLayerRole) {
    createPaperdollHero(game);
    auto storage = std::make_unique<Character>(pParty->pCharacters[0]);
    Character &hero = *storage;
    for (int face = 0; face < mm8::kPortraitCount; ++face) {
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, {"test:render-model", 1}, face, *pItemTable);
        for (ItemId id : pItemTable->items.indices()) {
            const auto &item = pItemTable->items[id];
            const bool expected = mm8::equipSlot(item.type).has_value() && mm8::canWearByAppearance(face, item.type);
            const bool present = std::ranges::any_of(contract.equipment, [id](const auto &key) {
                return key.nativeItem == std::to_underlying(id);
            });
            EXPECT_EQ(present, expected); // Includes every selected row, independently of one class's skill caps.
        }
        for (int stance = 0; stance < 6; ++stance) {
            SCOPED_TRACE(stance);
            hero.inventory.clear();
            for (ItemSlot slot : allItemSlots()) {
                if (slot == ITEM_SLOT_MAIN_HAND && (stance == 0 || stance == 2)) continue;
                if (slot == ITEM_SLOT_OFF_HAND && stance != 2 && stance != 3 && stance != 5) continue;
                for (ItemId id : pItemTable->items.indices()) {
                    const auto &item = pItemTable->items[id];
                    if (!mm8::canWearByAppearance(face, item.type)) continue;
                    const auto natural = mm8::equipSlot(item.type);
                    const bool match = slot == ITEM_SLOT_MAIN_HAND ? item.type == (stance == 4 ? ITEM_TYPE_TWO_HANDED : ITEM_TYPE_SINGLE_HANDED) :
                        slot == ITEM_SLOT_OFF_HAND ? item.type == (stance == 5 ? ITEM_TYPE_SINGLE_HANDED : ITEM_TYPE_SHIELD) :
                        slot >= ITEM_SLOT_RING1 ? item.type == ITEM_TYPE_RING : natural == slot;
                    if (!match) continue;
                    ASSERT_TRUE(equipPaperdollItem(&hero, slot, id));
                    break;
                }
            }
            assertAppearanceContract(hero, false);
            assertAppearanceContract(hero, true);
        }
    }
    EXPECT_THROW(makeMM8NativeAppearanceRequirements(GameTitle::MM7, {"test:model", 1}, 0, *pItemTable), Exception);
    EXPECT_THROW(makeMM8NativeAppearanceRequirements(GameTitle::MM8, {"mm8:reserved", 1}, 0, *pItemTable), Exception);
    EXPECT_THROW(makeMM8NativeAppearanceRequirements(GameTitle::MM8, {"test:model", 1}, 30, *pItemTable), Exception);
}

static Json inspectNativeBodyParts(int face) {
    const auto &art = mm8PaperdollFaces()[face];
    Json row = {{"face", face}, {"model", art.model}, {"supplied_body", art.suppliedBody}, {"parts", Json::array()}, {"ok", true}};
    if (!art.suppliedBody) {
        row["status"] = "empty-native-face-slot";
        return row;
    }
    const std::vector<std::pair<std::string, std::string>> pieces = art.model == 4 ?
        std::vector<std::pair<std::string, std::string>>{{"precomposed-dragon", art.background}} :
        std::vector<std::pair<std::string, std::string>>{{"body", art.body}, {"left-free", art.freeLeftArm},
            {"left-closed", art.closedLeftHand}, {"left-two-handed", art.twoHandedLeftArm},
            {"right-free", art.freeRightArm}, {"right-holding", art.holdingRightArm}, {"right-fingers", art.rightFingers}};
    for (const auto &[role, image] : pieces) {
        const auto &pixels = assets->getMM8PaperdollIcon(image, false)->rgba();
        const size_t visible = std::ranges::count_if(pixels.pixels(), [](Color c) { return c.a != 0; });
        const size_t transparent = pixels.pixels().size() - visible;
        const bool valid = pixels && visible && (art.model == 4 || transparent);
        EXPECT_TRUE(valid) << "Face " << face << " body part " << role;
        row["parts"].push_back({{"role", role}, {"width", pixels.width()}, {"height", pixels.height()},
            {"visible_pixels", visible}, {"transparent_pixels", transparent}, {"ok", valid}});
        row["ok"] = row["ok"].get<bool>() && valid;
    }
    row["status"] = row["ok"].get<bool>() ? "native-art-present" : "unexpected-missing-or-opaque-art";
    return row;
}

GAME_TEST(MM8Paperdoll, RegisteredSceneConsumesEverySelectedNativeBodyContractWithIndependentWireShadows) {
    createPaperdollHero(game);
    const auto portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    const auto bust = RgbaImage::solid(Color(70, 80, 90), 63, 73);
    const auto room = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    const auto body = RgbaImage::solid(Color(200, 100, 50), 4, 6);
    const std::array<mm8::AppearanceAssetInput, 4> assets = {{{"art:portrait", portrait}, {"art:bust", bust},
        {"art:room", room}, {"art:body", body}}};
    const mm8::AppearanceImageLayer layer{{"art:body", std::nullopt}, {2, 3}};
    const std::array<ItemType, 16> types = {ITEM_TYPE_SHIELD, ITEM_TYPE_SINGLE_HANDED, ITEM_TYPE_BOW, ITEM_TYPE_ARMOUR,
        ITEM_TYPE_HELMET, ITEM_TYPE_BELT, ITEM_TYPE_CLOAK, ITEM_TYPE_GAUNTLETS, ITEM_TYPE_BOOTS, ITEM_TYPE_AMULET,
        ITEM_TYPE_RING, ITEM_TYPE_RING, ITEM_TYPE_RING, ITEM_TYPE_RING, ITEM_TYPE_RING, ITEM_TYPE_RING};
    for (int face = 0; face < 30; ++face) {
        SCOPED_TRACE(face);
        const mm8::AppearanceModelRef ref{"test:scene-rig", 3};
        const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, ref, face, *pItemTable);
        mm8::AppearanceModelDefinition model{ref, {173, 378}, {}, {}};
        for (const auto &pose : contract.poses)
            model.poses.push_back({pose, {layer}});
        for (const auto &key : contract.equipment)
            model.equipment.push_back({key, {layer}}); // Even native omitted sublayers can have explicit registered art.
        mm8::AppearanceDefinition definition;
        definition.identity = {(face + 3) % 30, mm8::AppearanceRef{"test:scene-face", 2}};
        definition.name = "Selected model with an independent wire shadow";
        definition.model = ref;
        definition.portraits.fill({"art:portrait", std::nullopt});
        definition.innBust = {"art:bust", std::nullopt};
        definition.creationBackground = {"art:room", std::nullopt};
        const mm8::AppearanceCatalog catalog(GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assets);
        std::vector<mm8::AppearanceEquippedItem> equipment;
        for (int slot = 1; slot <= 16; ++slot) {
            const auto type = types[slot - 1];
            if (!mm8::canWearByAppearance(face, type))
                continue;
            const ItemId id = paperdollItemType(type);
            ASSERT_NE(id, ITEM_NULL);
            equipment.push_back({static_cast<ItemSlot>(slot), std::to_underlying(id), slot + 40, type});
        }
        for (bool jewelry : {false, true}) {
            const auto scene = mm8::makeAppearanceScene(catalog, definition.identity, ref, equipment, jewelry);
            EXPECT_EQ(scene.selection, (mm8::AppearanceSelection{*definition.identity.appearance, ref}));
            for (const auto &layer : scene.layers) {
                if (!layer.equipment)
                    continue;
                const auto owner = std::ranges::find(equipment, layer.equipment->inventoryIndex, &mm8::AppearanceEquippedItem::inventoryIndex);
                ASSERT_NE(owner, equipment.end());
                EXPECT_EQ(*layer.equipment, *owner);
                EXPECT_NE(std::ranges::find(contract.equipment,
                    mm8::AppearanceFitKey{owner->nativeItem, layer.pose, layer.part}), contract.equipment.end());
            }
            if (jewelry)
                for (const auto &item : equipment)
                    EXPECT_TRUE(std::ranges::any_of(scene.layers, [&](const auto &layer) { return layer.equipment == item; }));
        }
        if (mm8::canWearByAppearance(face, ITEM_TYPE_TWO_HANDED)) {
            std::erase_if(equipment, [](const auto &item) { return item.slot == ITEM_SLOT_OFF_HAND; });
            auto main = std::ranges::find(equipment, ITEM_SLOT_MAIN_HAND, &mm8::AppearanceEquippedItem::slot);
            ASSERT_NE(main, equipment.end());
            main->nativeItem = std::to_underlying(paperdollItemType(ITEM_TYPE_TWO_HANDED));
            main->type = ITEM_TYPE_TWO_HANDED;
            const auto scene = mm8::makeAppearanceScene(catalog, definition.identity, ref, equipment, false);
            if (std::ranges::find(contract.poses, "body") != contract.poses.end())
                EXPECT_TRUE(std::ranges::any_of(scene.layers, [](const auto &layer) { return layer.pose == "left-two-handed"; }));
        }
    }
}

GAME_TEST(MM8Paperdoll, NativeCursorMasksClearBackgroundsAndPreserveVisibleOutlines) {
    const auto arrow = engine->resources()->icon("micon1");
    ASSERT_TRUE(arrow);
    EXPECT_EQ(arrow[0][arrow.width() - 1].a, 0);
    EXPECT_GT(std::ranges::count(arrow.pixels(), 0, &Color::a), 0);
    EXPECT_GT(std::ranges::count(arrow.pixels(), Color(255, 255, 255)), 0);
    EXPECT_GT(std::ranges::count(arrow.pixels(), Color(19, 19, 19)), 0);
    const auto crosshair = engine->resources()->icon("micon2");
    ASSERT_TRUE(crosshair);
    EXPECT_EQ(crosshair[0][0].a, 0);
    EXPECT_GT(std::ranges::count(crosshair.pixels(), 0, &Color::a), 0);
    EXPECT_GT(std::ranges::count(crosshair.pixels(), Color(255, 255, 255)), 0);
    EXPECT_GT(std::ranges::count(crosshair.pixels(), Color(0, 0, 0)), 0); // Its black outline is not the transparent index.
}

GAME_TEST(MM8Paperdoll, EverySuppliedNativeBodyAndArmPieceDecodesWithVisibleForeground) {
    int articulated = 0, precomposed = 0, unavailable = 0;
    Json report = {{"faces", Json::array()}};
    for (int face = 0; face < mm8::kPortraitCount; ++face) {
        const auto row = inspectNativeBodyParts(face);
        report["faces"].push_back(row);
        if (!row["supplied_body"].get<bool>()) ++unavailable;
        else if (row["model"] == 4) ++precomposed;
        else ++articulated;
    }
    EXPECT_EQ(articulated, 26);
    EXPECT_EQ(precomposed, 2);
    EXPECT_EQ(unavailable, 2);
    if (std::getenv("MM8_PAPERDOLL_AUDIT_DIR"))
        mm8AuditWriteReport("body-assets", report);
}

static void equipAuditType(Character *hero, ItemSlot slot, ItemType type) {
    if (!mm8::canWearByAppearance(hero->uCurrentFace, type))
        return;
    ASSERT_TRUE(equipPaperdollItem(hero, slot, paperdollItemType(type)));
}

GAME_TEST(MM8Paperdoll, DISABLED_AllBodiesAndArmPosesAudit) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &hero = pParty->pCharacters[4];
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    constexpr std::array<std::string_view, 8> labels = {"bare", "one-hand", "shield", "weapon-shield", "two-hand", "dual", "outfit", "jewelry"};
    Json report = {{"faces", Json::array()}, {"scene_count", 0}, {"unexpected_art_failures", 0}};
    for (int face = 0; face < mm8::kPortraitCount; ++face) {
        SCOPED_TRACE(face);
        if (ringscreenactive()) {
            game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
            game.tick();
            ASSERT_FALSE(ringscreenactive());
        }
        hero.uCurrentFace = face;
        hero.inventory.clear();
        GameUI_ReloadPlayerPortraits(4, face);
        game.tick();
        Json row = inspectNativeBodyParts(face);
        row["scenes"] = Json::array();
        if (!row["ok"].get<bool>()) {
            report["unexpected_art_failures"] = report["unexpected_art_failures"].get<int>() + 1;
            report["faces"].push_back(row);
            continue;
        }
        RgbaImage sheet = RgbaImage::solid(Color(0, 0, 0), 4 * 173, 2 * 401);
        std::set<std::string> reached;
        for (int stance = 0; stance < labels.size(); ++stance) {
            hero.inventory.clear();
            if (stance == 1 || stance == 3 || stance == 5 || stance >= 6)
                equipAuditType(&hero, ITEM_SLOT_MAIN_HAND, ITEM_TYPE_SINGLE_HANDED);
            if (stance == 2 || stance == 3 || stance >= 6)
                equipAuditType(&hero, ITEM_SLOT_OFF_HAND, ITEM_TYPE_SHIELD);
            if (stance == 4)
                equipAuditType(&hero, ITEM_SLOT_MAIN_HAND, ITEM_TYPE_TWO_HANDED);
            if (stance == 5)
                equipAuditType(&hero, ITEM_SLOT_OFF_HAND, ITEM_TYPE_SINGLE_HANDED);
            if (stance >= 6) {
                for (ItemType type : {ITEM_TYPE_ARMOUR, ITEM_TYPE_BOW, ITEM_TYPE_HELMET, ITEM_TYPE_BELT, ITEM_TYPE_CLOAK,
                                     ITEM_TYPE_GAUNTLETS, ITEM_TYPE_BOOTS, ITEM_TYPE_AMULET})
                    equipAuditType(&hero, *mm8::equipSlot(type), type);
                for (int ring = 0; ring < 6; ++ring)
                    equipAuditType(&hero, ringSlot(ring), ITEM_TYPE_RING);
            }
            game.tick();
            if (stance == 7 && mm8PaperdollFaces()[face].suppliedBody) {
                game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
                game.tick();
                ASSERT_TRUE(ringscreenactive());
            }
            for (const auto &layer : makeMM8PaperdollLayers(hero, ringscreenactive())) {
                if (!layer.appearancePose.empty())
                    reached.insert(layer.appearancePose);
            }
            assertAppearanceContract(hero, ringscreenactive());
            RgbaImage frame = mm8AuditInventoryFrame(game, fmt::format("{:02} {}", face, labels[stance]));
            mm8AuditPaste(&sheet, {stance % 4 * 173, stance / 4 * 401}, frame, {467, 0, 173, 401});
            row["scenes"].push_back({{"stance", labels[stance]}, {"equipped_items", hero.inventory.size()},
                {"detail", ringscreenactive()}});
            report["scene_count"] = report["scene_count"].get<int>() + 1;
        }
        row["reached_body_roles"] = reached;
        if (mm8PaperdollFaces()[face].suppliedBody && mm8PaperdollFaces()[face].model != 4)
            for (std::string_view role : {"body", "left-free", "left-closed", "left-two-handed", "right-free", "right-holding", "right-fingers"})
                EXPECT_TRUE(reached.contains(std::string(role))) << face << " " << role;
        const std::string path = mm8PaperdollAuditPath(fmt::format("paperdoll-{:02}.png", face));
        writeOffscreenCapture(path.c_str(), sheet);
        row["capture"] = path;
        report["faces"].push_back(std::move(row));
    }
    mm8AuditWriteReport("paperdolls", report);
    EXPECT_EQ(report["scene_count"], 240);
    EXPECT_EQ(report["unexpected_art_failures"], 0);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

namespace {

using PaperdollOutfit = std::map<ItemSlot, ItemId>;

Pointi executablePaperdollPoint(uint32_t address) {
    const auto &exe = mm8::executable();
    return {exe.i32(address), exe.i32(address + 4)};
}

DrawnQuad paperdollQuad(std::string_view image, Pointi position, bool rotated = false) {
    return {fmt::format("mm8-paperdoll/{}/false/{}", rotated, ascii::toLower(image)), position};
}

void expectPaperdollDraw(const AccessibleVector<DrawnQuad> &frame, const std::vector<DrawnQuad> &expected) {
    std::vector<DrawnQuad> drawn;
    for (const auto &quad : frame)
        if (quad.texture.starts_with("mm8-paperdoll/"))
            drawn.push_back(quad);
    EXPECT_EQ(drawn, expected);
}

std::vector<DrawnQuad> expectedPaperdollDraw(int face, const PaperdollOutfit &outfit, bool detail) {
    const auto &art = mm8PaperdollFaces()[face];
    const int model = art.model;
    const auto &exe = mm8::executable();
    const Pointi origin = executablePaperdollPoint(0x4F7858);
    const auto get = [&](ItemSlot slot) {
        const auto it = outfit.find(slot);
        return it == outfit.end() ? ITEM_NULL : it->second;
    };
    std::vector<DrawnQuad> expected;
    const auto layer = [&](std::string_view image, Pointi relative) {
        expected.push_back(paperdollQuad(image, origin + relative));
    };
    const auto wearable = [&](ItemSlot slot, uint32_t table, int stride, int row, std::string_view suffix) {
        const auto &icon = pItemTable->items[get(slot)].iconName;
        Pointi position = executablePaperdollPoint(table + 8 * (model * stride + row));
        if (model == 2 && slot == ITEM_SLOT_ARMOUR && std::to_underlying(get(slot)) == 515)
            position.x += 17; // This fitted variant overlaps more of both Minotaur torsos at x32.
        layer(fmt::format("{}{}", icon, suffix), position);
    };
    const ItemId main = get(ITEM_SLOT_MAIN_HAND);
    const ItemId off = get(ITEM_SLOT_OFF_HAND);
    const ItemData empty;
    const auto &mainItem = main == ITEM_NULL ? empty : pItemTable->items[main];
    const auto &offItem = off == ITEM_NULL ? empty : pItemTable->items[off];
    const bool twoHands = mainItem.type == ITEM_TYPE_TWO_HANDED || (mainItem.skill == SKILL_SPEAR && off == ITEM_NULL);
    const bool drawOff = offItem.type != ITEM_TYPE_INVALID && mainItem.type != ITEM_TYPE_TWO_HANDED;
    const bool shield = drawOff && offItem.type == ITEM_TYPE_SHIELD;
    const int armor = std::to_underlying(get(ITEM_SLOT_ARMOUR));
    const int cloak = std::to_underlying(get(ITEM_SLOT_CLOAK));
    const int boots = std::to_underlying(get(ITEM_SLOT_BOOTS));
    const int belt = std::to_underlying(get(ITEM_SLOT_BELT));
    const int helm = std::to_underlying(get(ITEM_SLOT_HELMET));
    const int armorRow = armor == 533 ? 18 : armor >= 513 ? armor - 498 : armor - 84;
    const int cloakRow = cloak == 522 ? 5 : cloak - 122;
    const std::string_view cloakBack = model == 1 ? "v2a" : "v1a";
    const std::string_view cloakFront = model == 1 ? "v2b" : "v1b";
    const auto arm = [&](const std::string &image, uint32_t address, int stride) {
        layer(image, executablePaperdollPoint(address + stride * model));
    };

    layer(art.background, {});
    if (model < 4) {
        if (ItemId bow = get(ITEM_SLOT_BOW); bow != ITEM_NULL) {
            const auto &item = pItemTable->items[bow];
            layer(item.iconName, executablePaperdollPoint(0x4F7870 + model * 128) - item.paperdollAnchorOffset);
        }
        if (cloak)
            wearable(ITEM_SLOT_CLOAK, 0x4F7D80, 6, cloakRow, cloakBack);
        layer(art.body, executablePaperdollPoint(0x4F8120 + face * 8));
        arm(main != ITEM_NULL ? art.holdingRightArm : art.freeRightArm, main != ITEM_NULL ? 0x4F83A8 : 0x4F83A0, 16);
        if (twoHands)
            arm(art.twoHandedLeftArm, 0x4F8320, 8);
        else if (!drawOff)
            arm(art.freeLeftArm, 0x4F8300, 8);
        else if (shield)
            arm(art.closedLeftHand, 0x4F8340, 8);
        if (armor && model >= 2)
            wearable(ITEM_SLOT_ARMOUR, 0x4F7A60, 19, armorRow, model == 2 ? "v3" : "v4");
        if (armor && model < 2)
            wearable(ITEM_SLOT_ARMOUR, 0x4F7A60, 19, armorRow, fmt::format("v{}{}", model + 1, main == ITEM_NULL ? "a" : ""));
        if (boots)
            wearable(ITEM_SLOT_BOOTS, 0x4F7CC0, 6, boots == 518 ? 5 : boots - 132, fmt::format("v{}", model + 1));
        if (belt)
            wearable(ITEM_SLOT_BELT, 0x4F7F00, 6, belt == 537 ? 5 : belt - 117, model == 1 ? "v2" : "v1");
        if (cloak)
            wearable(ITEM_SLOT_CLOAK, 0x4F7E40, 6, cloakRow, cloakFront);
        if (helm) {
            const int row = helm == 520 ? 8 : helm == 521 ? 9 : helm == 536 ? 10 : helm - 109;
            const bool unisex = helm == 114 || helm == 115 || helm == 116 || helm == 536;
            const int variant = model == 1 && unisex ? 1 : model + 1;
            wearable(ITEM_SLOT_HELMET, 0x4F7FC0, 11, row, fmt::format("v{}", variant));
        }
        if (cloak == 126)
            wearable(ITEM_SLOT_CLOAK, 0x4F7E40, 6, cloakRow, model == 1 ? "v2c" : "v1c");
        if (main != ITEM_NULL) {
            const Pointi hand = executablePaperdollPoint(0x4F83A8 + model * 16);
            const Pointi grip = executablePaperdollPoint(0x4F7868 + model * 128);
            layer(mainItem.iconName, hand + grip + Pointi(5, -2) - mainItem.paperdollAnchorOffset);
            arm(art.rightFingers, 0x4F8360, 8);
        }
        if (drawOff) {
            const Pointi hand = executablePaperdollPoint(0x4F8300 + model * 8) + executablePaperdollPoint(0x4F8380 + model * 8);
            const Pointi grip = executablePaperdollPoint(0x4F7860 + model * 128);
            const Pointi anchor = offItem.paperdollAnchorOffset;
            if (shield) {
                layer(offItem.iconName, hand + grip - anchor);
            } else {
                const int width = engine->resources()->iconSize(offItem.iconName).w;
                expected.push_back(paperdollQuad(offItem.iconName, origin + hand + grip + Pointi(-anchor.y, anchor.x - width), true));
                arm(art.closedLeftHand, 0x4F8340, 8);
            }
        }
    }
    if (detail) {
        layer("backhand", {});
        for (int i = 0; i < 6; ++i)
            if (ItemId id = get(ringSlot(i)); id != ITEM_NULL)
                expected.push_back(paperdollQuad(pItemTable->items[id].iconName, {exe.i32(0x4F83E0 + i * 4), exe.i32(0x4F83F8 + i * 4)}));
        for (auto [slot, box] : {std::pair{ITEM_SLOT_AMULET, Pointi(486, 91)}, {ITEM_SLOT_GAUNTLETS, Pointi(577, 88)}}) {
            if (ItemId id = get(slot); id != ITEM_NULL) {
                const auto &icon = pItemTable->items[id].iconName;
                const Sizei size = engine->resources()->iconSize(icon);
                expected.push_back(paperdollQuad(icon, box + Pointi((46 - size.w) / 2, (80 - size.h) / 2)));
            }
        }
    }
    expected.push_back(paperdollQuad("magnif-b", {603, 299}));
    return expected;
}

void stagePaperdollOutfit(Character &hero, const PaperdollOutfit &outfit) {
    hero.inventory.clear();
    for (auto [slot, id] : outfit) {
        Item item;
        mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.inventory.tryEquip(slot, item, {id, pItemTable->itemSizes[id]})) << std::to_underlying(id);
    }
}

bool showsNativePortrait(const AccessibleVector<DrawnQuad> &frame, std::string_view image) {
    return frame.contains(DrawnQuad{ascii::toLower(image), mm8HudPortraitPosition(0)});
}

std::string nativePortraitFrame(int face, int frame) {
    const auto &exe = mm8::executable();
    return fmt::format("{}{:02}", exe.string(exe.u32(0x4FEB88 + face * 4)).value(), frame);
}

void checkNativeConditionPortraits(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                   std::initializer_list<std::pair<Condition, int>> conditions) {
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    ASSERT_NO_FATAL_FAILURE(fillPaperdollParty());
    auto &hero = pParty->pCharacters[0];
    const int health = hero.health;
    auto quads = tapes.hudQuads();
    auto mood = tapes.custom([&] { return hero.portrait; });
    engine->config->debug.NoDamage.setValue(true);
    test.startTaping();
    game.tick();
    for (int face = 0; face < mm8::kClassFaceCount; ++face) {
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        GameUI_ReloadPlayerPortraits(0, face);
        for (auto [condition, frame] : conditions) {
            SCOPED_TRACE(std::to_underlying(condition));
            hero.conditions.resetAll();
            hero.health = condition == CONDITION_UNCONSCIOUS ? 0 : health; // Regeneration wakes a member who still has hit points.
            hero.portrait = PORTRAIT_NORMAL;
            hero.portraitTimePassed = 0_ticks;
            hero.portraitTimeLength = Duration::fromRealtimeSeconds(60);
            if (condition != CONDITION_GOOD)
                hero.conditions.set(condition, pParty->GetPlayingTime());
            game.tick();
            const std::string image = condition == CONDITION_DEAD ? "dead" : condition == CONDITION_ERADICATED ? "eradcate" : nativePortraitFrame(face, frame);
            game.tick(); // The HUD draws before the frame's condition update.
            EXPECT_TRUE(showsNativePortrait(quads.back(), image)) << image;
            const PortraitId expected = condition == CONDITION_DEAD ? PORTRAIT_DEAD : condition == CONDITION_ERADICATED ? PORTRAIT_ERADICATED :
                static_cast<PortraitId>(frame);
            EXPECT_EQ(mood.back(), expected);
        }
    }
    hero.conditions.resetAll();
    hero.health = health;
}

} // namespace

GAME_TEST(MM8PaperdollNative, EveryItemUsesItsExecutableOffsetsInTheDrawTape) {
    // Every permitted body draws each equipment template at its own anchor, in the correct layer order.
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    auto &hero = pParty->pCharacters[0];
    auto quads = tapes.hudQuads();
    const ItemId one = paperdollItemType(ITEM_TYPE_SINGLE_HANDED);
    const ItemId shield = paperdollItemType(ITEM_TYPE_SHIELD);
    const ItemId armor = paperdollItemType(ITEM_TYPE_ARMOUR);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    for (int face = 0; face < mm8::kClassFaceCount; ++face) {
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        int checked = 0;
        for (bool detail : {false, true}) {
            if (detail != ringscreenactive()) {
                game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
                game.tick();
                ASSERT_EQ(ringscreenactive(), detail);
            }
            for (ItemId id : pItemTable->items.indices()) {
                if (arcomage::isChampionshipRing(GameTitle::MM8, id))
                    continue;
                const auto &item = pItemTable->items[id];
                const auto slot = mm8::equipSlot(item.type);
                if (!slot || !mm8::canWearByAppearance(face, item.type) || mm8::isPlateArmorOnTrollBody(face, item.type, item.skill))
                    continue;
                const bool jewelry = *slot == ITEM_SLOT_RING1 || *slot == ITEM_SLOT_AMULET || *slot == ITEM_SLOT_GAUNTLETS;
                if (detail != jewelry)
                    continue;
                SCOPED_TRACE(std::to_underlying(id));
                PaperdollOutfit outfit{{*slot, id}};
                if (*slot == ITEM_SLOT_RING1) {
                    for (int i = 1; i < 6; ++i)
                        outfit.emplace(ringSlot(i), id);
                }
                ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, outfit));
                game.tick();
                expectPaperdollDraw(quads.back(), expectedPaperdollDraw(face, outfit, detail));
                ++checked;
                PaperdollOutfit overlap = outfit;
                if (*slot == ITEM_SLOT_ARMOUR) {
                    overlap.emplace(ITEM_SLOT_MAIN_HAND, one);
                    overlap.emplace(ITEM_SLOT_CLOAK, static_cast<ItemId>(126));
                } else if (*slot == ITEM_SLOT_CLOAK) {
                    overlap.emplace(ITEM_SLOT_ARMOUR, armor);
                    if (mm8::canWearByAppearance(face, ITEM_TYPE_HELMET))
                        overlap.emplace(ITEM_SLOT_HELMET, static_cast<ItemId>(109));
                } else if (item.type == ITEM_TYPE_SHIELD) {
                    overlap.emplace(ITEM_SLOT_MAIN_HAND, one);
                } else if (item.type == ITEM_TYPE_SINGLE_HANDED || item.type == ITEM_TYPE_WAND) {
                    overlap.emplace(ITEM_SLOT_OFF_HAND, shield);
                }
                if (overlap != outfit) {
                    ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, overlap));
                    game.tick();
                    expectPaperdollDraw(quads.back(), expectedPaperdollDraw(face, overlap, false));
                }
                if (item.type == ITEM_TYPE_SINGLE_HANDED && (item.skill == SKILL_DAGGER || item.skill == SKILL_SWORD)) {
                    const PaperdollOutfit dual{{ITEM_SLOT_MAIN_HAND, one}, {ITEM_SLOT_OFF_HAND, id}};
                    ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, dual));
                    game.tick();
                    expectPaperdollDraw(quads.back(), expectedPaperdollDraw(face, dual, false));
                }
            }
        }
        constexpr std::array<int, 5> bodyItemCounts = {219, 219, 202, 213, 17};
        EXPECT_EQ(checked, bodyItemCounts[mm8PaperdollFaces()[face].model]);
    }
}

GAME_TEST(MM8PaperdollNative, OverlappingGearKeepsTheRightArmPoseAndLayerOrder) {
    // Cloak hems and collars surround armor, and hand occupancy picks the correct exposed arm.
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    auto &hero = pParty->pCharacters[0];
    const ItemId armor = paperdollItemType(ITEM_TYPE_ARMOUR);
    const ItemId cloak = static_cast<ItemId>(126);
    const ItemId shield = paperdollItemType(ITEM_TYPE_SHIELD);
    const ItemId two = paperdollItemType(ITEM_TYPE_TWO_HANDED);
    const auto weapon = std::ranges::find_if(pItemTable->items, [](const ItemData &item) { return item.skill == SKILL_DAGGER && item.type == ITEM_TYPE_SINGLE_HANDED; });
    const auto spear = std::ranges::find_if(pItemTable->items, [](const ItemData &item) { return item.skill == SKILL_SPEAR && item.type == ITEM_TYPE_SINGLE_HANDED; });
    ASSERT_NE(weapon, pItemTable->items.end());
    ASSERT_NE(spear, pItemTable->items.end());
    const ItemId dagger = static_cast<ItemId>(std::to_underlying(ITEM_FIRST_VALID) + (weapon - pItemTable->items.begin()));
    const ItemId spearId = static_cast<ItemId>(std::to_underlying(ITEM_FIRST_VALID) + (spear - pItemTable->items.begin()));
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    for (int face = 0; face < mm8::kClassFaceCount; ++face) {
        if (!mm8::canWearByAppearance(face, ITEM_TYPE_ARMOUR))
            continue;
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        for (auto [main, off] : {std::pair{ITEM_NULL, ITEM_NULL}, {dagger, shield}, {dagger, dagger}, {spearId, ITEM_NULL},
                                {spearId, shield}, {two, ITEM_NULL}, {two, shield}}) {
            SCOPED_TRACE(std::to_underlying(main));
            SCOPED_TRACE(std::to_underlying(off));
            PaperdollOutfit outfit{{ITEM_SLOT_ARMOUR, armor}, {ITEM_SLOT_CLOAK, cloak}};
            if (mm8::canWearByAppearance(face, ITEM_TYPE_HELMET))
                outfit.emplace(ITEM_SLOT_HELMET, static_cast<ItemId>(109));
            if (main != ITEM_NULL)
                outfit.emplace(ITEM_SLOT_MAIN_HAND, main);
            if (off != ITEM_NULL)
                outfit.emplace(ITEM_SLOT_OFF_HAND, off);
            ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, outfit)); // The conflicting offhand is a legacy occupancy fixture.
            game.tick();
            expectPaperdollDraw(quads.back(), expectedPaperdollDraw(face, outfit, false));
        }
    }

    auto &fix = engine->config->gameplay.FixMM8NativePaperdoll;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    hero.uCurrentFace = 0;
    ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, {{ITEM_SLOT_MAIN_HAND, spearId}}));
    const auto &art = mm8PaperdollFaces()[0];
    const Pointi origin = executablePaperdollPoint(0x4F7858);
    const DrawnQuad supported = paperdollQuad(art.twoHandedLeftArm, origin + executablePaperdollPoint(0x4F8320 + 8 * art.model));
    const DrawnQuad unsupported = paperdollQuad(art.freeLeftArm, origin + executablePaperdollPoint(0x4F8300 + 8 * art.model));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        fix.setValue(fixed);
        game.tick();
        EXPECT_CONTAINS(quads.back(), fixed ? supported : unsupported);
        EXPECT_FALSE(quads.back().contains(fixed ? unsupported : supported));
    }
    test.stopTaping();
}

GAME_TEST(MM8PaperdollNative, EquippingATwoHandedWeaponFromTheCursorReplacesTheShield) {
    // Equipping a two-handed weapon puts the shield on the cursor and draws the two-handed arm.
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    auto &hero = pParty->pCharacters[0];
    const ItemId shield = paperdollItemType(ITEM_TYPE_SHIELD);
    const ItemId two = paperdollItemType(ITEM_TYPE_TWO_HANDED);
    const PaperdollOutfit initial{{ITEM_SLOT_OFF_HAND, shield}};
    ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, initial));
    auto quads = tapes.hudQuads();
    auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto hands = tapes.custom([&] {
        const auto main = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
        const auto off = hero.inventory.entry(ITEM_SLOT_OFF_HAND);
        return std::pair{main ? main->itemId : ITEM_NULL, off ? off->itemId : ITEM_NULL};
    });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    expectPaperdollDraw(quads.back(), expectedPaperdollDraw(hero.uCurrentFace, initial, false));
    pParty->setHoldingItem(registeredHeldEquipment(hero, two));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    EXPECT_EQ(hands, tape(std::pair{ITEM_NULL, shield}, std::pair{two, ITEM_NULL}));
    EXPECT_EQ(cursor, tape(ITEM_NULL, shield));
    expectPaperdollDraw(quads.back(), expectedPaperdollDraw(hero.uCurrentFace, {{ITEM_SLOT_MAIN_HAND, two}}, false));
}

GAME_TEST(MM8PaperdollNative, BootsDrawOverTheVampiresLeatherJerkin) {
    // A female vampire's leather jerkin covered her boots on the paper doll.
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game, vampireFace));
    auto &hero = pParty->pCharacters[0];
    auto quads = tapes.hudQuads();
    auto worn = tapes.custom([&] {
        const auto armour = hero.inventory.entry(ITEM_SLOT_ARMOUR);
        const auto boots = hero.inventory.entry(ITEM_SLOT_BOOTS);
        return std::pair{armour ? armour->itemId : ITEM_NULL, boots ? boots->itemId : ITEM_NULL};
    });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    for (ItemId id : {leatherJerkin, walkingBoots}) {
        pParty->setHoldingItem(registeredHeldEquipment(hero, id));
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
    }
    EXPECT_EQ(worn, tape(std::pair{ITEM_NULL, ITEM_NULL}, std::pair{leatherJerkin, ITEM_NULL}, std::pair{leatherJerkin, walkingBoots}));
    const std::string jerkin = paperdollQuad("item084v2a", {}).texture; // The female body's jerkin with an empty right hand.
    const std::string boots = paperdollQuad("item132v2", {}).texture;
    std::vector<std::string> gear;
    for (const DrawnQuad &quad : quads.back())
        if (quad.texture == jerkin || quad.texture == boots)
            gear.push_back(quad.texture);
    EXPECT_EQ(gear, (std::vector<std::string>{jerkin, boots}));
}

GAME_TEST(MM8PaperdollNative, FatigueAndMentalConditionsUseTheCurrentFace) {
    // Fatigue and mental conditions resolve separately on each face, including normal presentation for Zombie.
    checkNativeConditionPortraits(game, test, tapes, {{CONDITION_GOOD, 1}, {CONDITION_ZOMBIE, 1}, {CONDITION_CURSED, 2},
        {CONDITION_WEAK, 3}, {CONDITION_FEAR, 5}, {CONDITION_DRUNK, 6}, {CONDITION_INSANE, 7}});
}

GAME_TEST(MM8PaperdollNative, PoisonAndDiseaseSeveritiesShareTheirOwnFamilyFrame) {
    // All severities use the frame for their respective condition family.
    checkNativeConditionPortraits(game, test, tapes, {{CONDITION_POISON_WEAK, 8}, {CONDITION_POISON_MEDIUM, 8}, {CONDITION_POISON_SEVERE, 8},
        {CONDITION_DISEASE_WEAK, 9}, {CONDITION_DISEASE_MEDIUM, 9}, {CONDITION_DISEASE_SEVERE, 9}});
}

GAME_TEST(MM8PaperdollNative, SleepParalysisUnconsciousnessAndStoneUseDistinctFrames) {
    // Inactive members show which condition prevents them from acting.
    checkNativeConditionPortraits(game, test, tapes, {{CONDITION_SLEEP, 4}, {CONDITION_PARALYZED, 10},
        {CONDITION_UNCONSCIOUS, 11}, {CONDITION_PETRIFIED, 12}});
}

GAME_TEST(MM8PaperdollNative, DeathAndEradicationUseTheirSharedTerminalArt) {
    // Death and eradication replace the current face with different shared icons.
    checkNativeConditionPortraits(game, test, tapes, {{CONDITION_DEAD, 0}, {CONDITION_ERADICATED, 0}});
}

GAME_TEST(MM8PaperdollNative, EveryReactionAndTalkingFrameUsesTheCurrentFace) {
    // Every animation frame, including all four talking poses, draws its own picture on every supplied face.
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    auto &hero = pParty->pCharacters[0];
    PortraitFrameTable original;
    deserialize(engine->resources()->eventsData("dpft.bin"), &original);
    ASSERT_EQ(original.pFrames.size(), 76);
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    for (int face = 0; face < mm8::kClassFaceCount; ++face) {
        SCOPED_TRACE(face);
        hero.uCurrentFace = face;
        GameUI_ReloadPlayerPortraits(0, face);
        PortraitId mood = PORTRAIT_INVALID;
        Duration elapsed;
        for (const auto &frame : original.pFrames) {
            if (frame.portrait != PORTRAIT_INVALID) {
                mood = frame.portrait;
                elapsed = 0_ticks;
            }
            if (mood == PORTRAIT_INVALID)
                continue;
            SCOPED_TRACE(std::to_underlying(mood));
            ASSERT_GE(frame.textureIndex, 1);
            ASSERT_LE(frame.textureIndex, 56);
            const auto image = nativePortraitFrame(face, frame.textureIndex);
            ASSERT_GT(engine->resources()->iconSize(image).w, 0);
            hero.portrait = PORTRAIT_NORMAL;
            if (mood >= PORTRAIT_TALK && mood <= PORTRAIT_MOUTH_OPEN_O) {
                hero.playEmotion(PORTRAIT_TALK, Duration::fromRealtimeSeconds(60));
                hero.talkAnimation.restoreState({mood, elapsed});
            } else {
                hero.playEmotion(mood, Duration::fromRealtimeSeconds(60));
                hero.portraitTimePassed = elapsed;
            }
            game.tick();
            EXPECT_TRUE(showsNativePortrait(quads.back(), image)) << frame.textureIndex;
            elapsed += frame.frameLength;
        }
    }
}

namespace {

void checkPaperdollWindowScales(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool capture) {
    struct Mode {
        const char *name;
        Sizei windowSize;
        Recti canvas;
        int filter;
        Sizei renderSize = {640, 480};
    };
    constexpr std::array modes = {
        Mode{"native", {640, 480}, {0, 0, 640, 480}, 2},
        Mode{"double", {1280, 960}, {0, 0, 1280, 960}, 2},
        Mode{"wide", {1280, 720}, {160, 0, 960, 720}, 2},
        Mode{"tall", {800, 1000}, {0, 200, 800, 600}, 2},
        Mode{"linear", {960, 720}, {0, 0, 960, 720}, 1},
        Mode{"high-resolution", {1280, 960}, {0, 0, 1280, 960}, 2, {1280, 960}},
        Mode{"wide-render", {1280, 720}, {160, 0, 960, 720}, 1, {1280, 720}},
        Mode{"unfiltered", {1280, 720}, {160, 0, 960, 720}, 0},
    };
    ASSERT_NO_FATAL_FAILURE(createPaperdollHero(game));
    auto &hero = pParty->pCharacters[0];
    const ItemId ring = paperdollItemType(ITEM_TYPE_RING);
    const PaperdollOutfit outfit{{ITEM_SLOT_ARMOUR, paperdollItemType(ITEM_TYPE_ARMOUR)}, {ITEM_SLOT_CLOAK, static_cast<ItemId>(126)},
        {ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED)}, {ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SHIELD)},
        {ITEM_SLOT_RING3, ring}, {ITEM_SLOT_AMULET, paperdollItemType(ITEM_TYPE_AMULET)}, {ITEM_SLOT_GAUNTLETS, paperdollItemType(ITEM_TYPE_GAUNTLETS)}};
    const auto expected = expectedPaperdollDraw(hero.uCurrentFace, outfit, true);
    auto quads = tapes.hudQuads();
    auto ringOwner = tapes.custom([&] {
        auto entry = hero.inventory.entry(ITEM_SLOT_RING3);
        return entry ? entry->itemId : ITEM_NULL;
    });
    auto cursor = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openPaperdollInventory(game));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    for (const auto &mode : modes) {
        SCOPED_TRACE(mode.name);
        ASSERT_NO_FATAL_FAILURE(stagePaperdollOutfit(hero, outfit));
        engine->config->graphics.RenderFilter.setValue(mode.filter);
        engine->config->graphics.RenderWidth.setValue(mode.renderSize.w);
        engine->config->graphics.RenderHeight.setValue(mode.renderSize.h);
        game.resizeWindow(mode.windowSize.w, mode.windowSize.h);
        game.tick();
        ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
        ASSERT_EQ(render->GetPresentDimensions(), mode.windowSize);
        expectPaperdollDraw(quads.back(), expected);
        EXPECT_EQ(ringOwner.back(), ring);
        EXPECT_EQ(cursor.back(), ITEM_NULL);

        if (capture) {
            const auto path = mm8PaperdollAuditPath(fmt::format("paperdoll-ui04-{}.png", mode.name));
            RgbaImage frame;
            game.runGameRoutine([&] {
                render->ClearTarget(Color(0, 0, 0));
                engine->drawWorld();
                engine->drawHUD();
                render->flushAndScale();
                auto pixels = RgbaImage::uninitialized(mode.windowSize.w, mode.windowSize.h);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                glReadBuffer(GL_BACK);
                glReadPixels(0, 0, pixels.width(), pixels.height(), GL_RGBA, GL_UNSIGNED_BYTE, pixels.pixels().data());
                frame = flipVertically(pixels);
                for (Color &pixel : frame.pixels())
                    pixel.a = 255;
            });
            writeOffscreenCapture(path.c_str(), frame);
        }

        const int ringX = mm8::executable().i32(0x4F83E0 + 8);
        const Sizei ringSize = engine->resources()->iconSize(pItemTable->items[ring].iconName);
        const Pointi native(ringX + ringSize.w / 2, mm8::executable().i32(0x4F83F8 + 8) + ringSize.h / 2);
        const Pointi position(mode.canvas.x + native.x * mode.canvas.w / 640, mode.canvas.y + native.y * mode.canvas.h / 480);
        for (auto type : {EVENT_MOUSE_BUTTON_PRESS, EVENT_MOUSE_BUTTON_RELEASE}) {
            auto event = std::make_unique<PlatformMouseEvent>();
            event->type = type;
            event->window = application->window();
            event->button = BUTTON_LEFT;
            event->buttons = type == EVENT_MOUSE_BUTTON_PRESS ? BUTTON_LEFT : BUTTON_NONE;
            event->pos = position;
            game.postEvent(std::move(event));
        }
        game.tick();
        EXPECT_EQ(cursor.back(), ring);
        EXPECT_EQ(ringOwner.back(), ITEM_NULL);
        pParty->takeHoldingItem();
    }
    game.pressGuiButton("CharacterWindow_Exit");
    game.tick(2); // Exit queues Escape for the following frame.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(render->GetRenderDimensions(), modes.back().windowSize);
    engine->config->graphics.RenderFilter.setValue(2);
    game.resizeWindow(640, 480);
    game.tick();
}

} // namespace

GAME_TEST(MM8PaperdollNative, PaperdollUsesTheSameCanvasAndPickTargetAtWindowScales) {
    // A physical click in the scaled third ring slot selects its equipped owner.
    checkPaperdollWindowScales(game, test, tapes, false);
}

GAME_TEST(MM8PaperdollNative, DISABLED_PresentedPaperdollCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    checkPaperdollWindowScales(game, test, tapes, true);
}

GAME_TEST(MM8Paperdoll, DISABLED_AppearanceContractCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &fifth = pParty->pCharacters[4];
    fifth.inventory.clear();
    fifth.uCurrentFace = 20;
    GameUI_ReloadPlayerPortraits(4, fifth.uCurrentFace);
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_ARMOUR, paperdollItem("item084")));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED)));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SHIELD)));
    for (const auto &[position, type] : std::array{std::pair{Pointi(0, 0), ITEM_TYPE_RING},
        std::pair{Pointi(13, 8), ITEM_TYPE_RING}, std::pair{Pointi(4, 2), ITEM_TYPE_TWO_HANDED}}) {
        Item item;
        mm8::setItemIdIntoNull(&item, paperdollItemType(type), std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(fifth.inventory.tryAdd(position, item));
    }
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    assertAppearanceContract(fifth, false);
    game.pressAndReleaseButton(BUTTON_LEFT, {250, 200}); // Empty inventory cell makes cursor transparency visible.
    game.tick();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8Paperdoll, DISABLED_OffscreenCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_PAPERDOLL_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string native = std::string(stem) + "-native.png";
    const std::string unavailable = std::string(stem) + "-unavailable.png";
    const std::string skills = std::string(stem) + "-skills.png";
    const std::string stats = std::string(stem) + "-stats.png";
    const std::string awards = std::string(stem) + "-awards.png";
    ASSERT_TRUE(isOffscreenCapturePath(native.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(unavailable.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(skills.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(stats.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(awards.c_str()));
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &fifth = pParty->pCharacters[4];
    fifth.inventory.clear();
    fifth.uCurrentFace = 20;
    GameUI_ReloadPlayerPortraits(4, fifth.uCurrentFace);
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_ARMOUR, paperdollItem("item084")));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED)));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SHIELD)));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    writeOffscreenCapture(native.c_str(), drawOffscreenGameFrame(game, true));
    fifth.uCurrentFace = 29;
    GameUI_ReloadPlayerPortraits(4, fifth.uCurrentFace);
    game.tick();
    writeOffscreenCapture(unavailable.c_str(), drawOffscreenGameFrame(game, true));
    // Explicit synthetic learned-state layout fixture: all four special rows on one body, not a native class template.
    fifth.uCurrentFace = 0;
    GameUI_ReloadPlayerPortraits(4, fifth.uCurrentFace);
    fifth.name = "Skill layout fixture";
    for (int native = 0; native < 39; ++native)
        fifth.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION})
        fifth.setSkillValue(skill, CombinedSkillValue::novice(2));
    fifth.uSkillPoints = 20;
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    writeOffscreenCapture(skills.c_str(), drawOffscreenGameFrame(game, true));
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    writeOffscreenCapture(stats.c_str(), drawOffscreenGameFrame(game, true));
    for (AwardId award : allAwards())
        if (!pAwards[award].pText.empty())
            fifth._achievedAwardsBits.set(award);
    pParty->uNumArcomageWins = 31;
    pParty->uNumArcomageLoses = 32;
    pParty->uNumDeaths = 33;
    pParty->uNumBountiesCollected = 34;
    pParty->uNumPrisonTerms = 35;
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    writeOffscreenCapture(awards.c_str(), drawOffscreenGameFrame(game, true));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8CharacterTabs, DISABLED_HelpLayeringCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_CHARACTER_HELP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    createPaperdollHero(game);
    fillPaperdollParty();
    auto &hero = pParty->pCharacters[4];
    hero.name = "Popup layering fixture";
    for (Skill skill : {SKILL_SWORD, SKILL_AXE, SKILL_BOW, SKILL_FIRE, SKILL_WATER, SKILL_SPIRIT, SKILL_BODY})
        hero.setSkillValue(skill, CombinedSkillValue::novice(2));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    struct Case {
        const char *name;
        const char *button;
        Pointi position;
        std::string description;
    };
    for (const auto &entry : std::array{
            Case{"stats", "CharacterWindow_Stats", {30, 86}, localization->attributeDescription(ATTRIBUTE_MIGHT)},
            Case{"class", "CharacterWindow_Stats", {30, 40}, localization->classDescription(hero)},
            Case{"skills", "CharacterWindow_Skills", {30, 40}, localization->skillPointsDescription()},
            Case{"blank", "CharacterWindow_Stats", {250, 205}, ""}}) {
        SCOPED_TRACE(entry.name);
        const auto path = fmt::format("{}-{}.png", stem, entry.name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        game.pressGuiButton(entry.button);
        game.tick();
        game.moveMouse(entry.position);
        game.tick();
        const auto baseline = drawOffscreenGameFrame(game, true);
        game.pressButton(BUTTON_RIGHT, entry.position);
        game.tick();
        const auto frame = drawOffscreenGameFrame(game, true);
        writeOffscreenCapture(path.c_str(), frame);
        if (entry.description.empty()) {
            int changedPanelPixels = 0;
            for (int row = 24; row < 334; ++row)
                for (int x = 0; x < 466; ++x)
                    changedPanelPixels += frame[row][x] != baseline[row][x];
            EXPECT_EQ(changedPanelPixels, 0);
            game.releaseButton(BUTTON_RIGHT, entry.position);
            game.tick();
            continue;
        }
        RgbaImage popupOnly;
        game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            render->BeginScene2D();
            UI_OnMouseRightClick(entry.position);
            render->flushAndScale();
            popupOnly = render->MakeFullScreenshot();
            for (auto &pixel : popupOnly.pixels())
                pixel.a = 255;
        });
        const int height = assets->pFontSmallnum->CalcTextHeight(entry.description, 384, 24) + 2 * assets->pFontLucida->GetHeight() + 24;
        ASSERT_LT(height, 480);
        int y = entry.position.y + 30;
        if (y + height > 480)
            y = std::max(0, entry.position.y - height - 30);
        int changedPopupPixels = 0, changedUncoveredPixels = 0;
        for (int row = y + 12; row < y + height - 12; ++row)
            for (int x = 140; x < 500; ++x)
                changedPopupPixels += frame[row][x] != popupOnly[row][x];
        for (int row = 60; row < 320; ++row)
            for (int x = 0; x < 128; ++x)
                changedUncoveredPixels += frame[row][x] != baseline[row][x];
        EXPECT_EQ(changedPopupPixels, 0); // Opaque help must match its own rendering without labels showing through.
        EXPECT_EQ(changedUncoveredPixels, 0);
        game.releaseButton(BUTTON_RIGHT, entry.position);
        game.tick();
    }
}

GAME_TEST(MM8CharacterTabs, StatsHelpUsesTheClassHeaderAndRejectsBlankSpace) {
    createPaperdollHero(game);
    fillPaperdollParty();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    auto titles = tapes.titleLines();
    test.startTaping();
    const auto checkHint = [&](Pointi point, std::string_view title) {
        game.pressButton(BUTTON_RIGHT, point);
        game.tick();
        if (title.empty()) {
            EXPECT_TRUE(titles.back().empty()) << point.x << "," << point.y;
        } else {
            EXPECT_TRUE(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) {
                return line.text.find(title) != std::string::npos;
            })) << point.x << "," << point.y;
        }
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
    };
    const auto className = localization->expand(localization->className(pParty->activeCharacter()));
    checkHint({24, 33}, className);
    checkHint({264, 51}, className);
    checkHint({318, 33}, localization->str(LSTR_SKILL_POINTS));
    for (Pointi point : {Pointi(23, 33), Pointi(24, 32), Pointi(265, 33), Pointi(24, 52), Pointi(10, 60), Pointi(250, 205)})
        checkHint(point, "");
}

GAME_TEST(MM8CharacterTabs, StatsAndSkillRowsFollowTheNativePanelAndHoverRegions) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.name = "Panel fixture";
    hero.pActiveSkills.fill(CombinedSkillValue::none());
    hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(2));
    hero.uSkillPoints = 20;
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    auto quads = tapes.hudQuads();
    auto rank = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_SWORD).level(); });
    auto points = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
    openPaperdollInventory(game);
    test.startTaping();
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    EXPECT_TRUE(quads.back().contains(DrawnQuad{"fr_stats", {0, 23}}));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.position == Pointi(16, 68) && line.text.starts_with(localization->str(LSTR_MIGHT));
    }));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.position == Pointi(264, 65) && line.text.starts_with(localization->str(LSTR_AGE));
    }));
    game.pressButton(BUTTON_RIGHT, {30, 86});
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(titles.back(), [](const DrawnLine &line) {
        return line.text.find(localization->str(LSTR_MIGHT)) != std::string::npos;
    }));
    game.releaseButton(BUTTON_RIGHT, {30, 86});
    game.tick();
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    EXPECT_TRUE(quads.back().contains(DrawnQuad{"fr_skill", {0, 23}}));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [](const DrawnText &line) {
        return line.position == Pointi(16, 34) && line.text == localization->str(LSTR_SKILLS_FOR);
    }));
    const auto row = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "CharacterSkill_1", &GUIButton::id);
    ASSERT_NE(row, pGUIWindow_CurrentMenu->vButtons.end());
    const int rowY = 3 * assets->pFontLucida->GetHeight() + 25;
    EXPECT_EQ((*row)->rect, Recti(24, rowY, 194, assets->pFontLucida->GetHeight() - 3));
    EXPECT_TRUE(std::ranges::any_of(text.back(), [rowY](const DrawnText &line) {
        return line.position == Pointi(24, rowY) && line.text == localization->skillName(SKILL_SWORD);
    }));
    game.pressAndReleaseButton(BUTTON_LEFT, {217, rowY});
    game.tick();
    EXPECT_EQ(rank, tape(2, 3));
    EXPECT_EQ(points, tape(20, 17));
}

GAME_TEST(MM8CharacterTabs, AwardsUseNativeCountersAndReachTheLastRowThroughTheVisibleScrollTrack) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.name = "Award fixture";
    pParty->uNumArcomageWins = 31;
    pParty->uNumArcomageLoses = 32;
    pParty->uNumDeaths = 33;
    pParty->uNumBountiesCollected = 34;
    pParty->uNumPrisonTerms = 35;
    pParty->uNumArenaWins[ARENA_LEVEL_PAGE] = 36;
    pParty->uNumArenaWins[ARENA_LEVEL_SQUIRE] = 37;
    pParty->uNumArenaWins[ARENA_LEVEL_KNIGHT] = 38;
    pParty->uNumArenaWins[ARENA_LEVEL_LORD] = 39;
    auto text = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    openPaperdollInventory(game);
    test.startTaping();
    const std::array counters = {std::pair(36, 31), std::pair(37, 32), std::pair(43, 33), std::pair(44, 34),
        std::pair(45, 35), std::pair(46, 36), std::pair(47, 37), std::pair(48, 38), std::pair(49, 39)};
    for (const auto &[id, value] : counters) {
        SCOPED_TRACE(id);
        hero._achievedAwardsBits.reset();
        const AwardId award = static_cast<AwardId>(id);
        hero._achievedAwardsBits.set(award);
        game.pressGuiButton("CharacterWindow_Awards");
        game.tick();
        const std::string expected = fmt::sprintf(pAwards[award].pText, value);
        EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) {
            return line.position == Pointi(0, 0) && line.text == expected;
        }));
        EXPECT_TRUE(quads.back().contains(DrawnQuad{"fr_award", {0, 23}}));
        EXPECT_TRUE(quads.back().contains(DrawnQuad{"ar_up_up", {434, 64}}));
        EXPECT_TRUE(quads.back().contains(DrawnQuad{"ar_dn_up", {434, 311}}));
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
    }
    std::vector<AwardId> awards;
    for (AwardId award : allAwards()) {
        if (!pAwards[award].pText.empty()) {
            hero._achievedAwardsBits.set(award);
            awards.push_back(award);
        }
    }
    std::stable_sort(awards.begin(), awards.end(), [](AwardId a, AwardId b) { return pAwards[a].uPriority < pAwards[b].uPriority; });
    std::vector<std::string> expectedRows;
    for (AwardId award : awards) {
        const auto counter = std::ranges::find_if(counters, [award](const auto &row) { return row.first == std::to_underlying(award); });
        expectedRows.push_back(counter == counters.end() ? pAwards[award].pText : fmt::sprintf(pAwards[award].pText, counter->second));
    }
    ASSERT_FALSE(expectedRows.empty());
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    auto awardAtTop = [&] {
        const auto row = std::ranges::find_if(text.back(), [&](const DrawnText &line) {
            return line.position == Pointi(0, 0) && std::ranges::find(expectedRows, line.text) != expectedRows.end();
        });
        return row == text.back().end() ? std::string() : row->text;
    };
    const std::string first = awardAtTop();
    ASSERT_FALSE(first.empty());
    game.pressAndReleaseButton(BUTTON_LEFT, {434, 311});
    game.tick();
    EXPECT_NE(awardAtTop(), first);
    game.pressAndReleaseButton(BUTTON_LEFT, {434, 64});
    game.tick();
    EXPECT_EQ(awardAtTop(), first);
    game.pressAndReleaseButton(BUTTON_LEFT, {449, 306});
    game.tick();
    const std::string atEnd = awardAtTop();
    EXPECT_NE(atEnd, first);
    EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) { return line.text == expectedRows.back(); }));
    game.pressAndReleaseButton(BUTTON_LEFT, {434, 311});
    game.tick();
    EXPECT_EQ(awardAtTop(), atEnd);
    game.pressAndReleaseButton(BUTTON_LEFT, {434, 80});
    game.tick();
    EXPECT_EQ(awardAtTop(), first);
}

GAME_TEST(MM8Paperdoll, AppearanceFileLoaderUsesSelectedNativeContractsRatherThanAuthoredFitClaims) {
    createPaperdollHero(game);
    MemoryFileSystem files("appearance-native-contracts");
    Json manifest = {{"version", 1}, {"game", "mm8"}, {"assets", Json::array()},
        {"models", Json::array()}, {"appearances", Json::array()}};
    for (const auto &[name, size] : std::array<std::pair<std::string, Sizei>, 4>{{
        {"portrait", {59, 79}}, {"bust", {63, 73}}, {"room", {172, 378}}, {"body", {4, 6}}}}) {
        manifest["assets"].push_back({{"id", "art:" + name}, {"path", name + ".png"}});
        files.write("mods/mm8/appearances/" + name + ".png", png::encode(RgbaImage::solid(Color(20, 40, 60), size)));
    }
    for (int face : {0, 20, 24, 28}) {
        const mm8::AppearanceModelRef ref{"test:rig" + std::to_string(face), 3};
        const auto contract = makeMM8NativeAppearanceRequirements(GameTitle::MM8, ref, face, *pItemTable);
        Json model = {{"id", ref.id}, {"version", ref.version}, {"nativeTemplate", face}, {"canvas", {173, 378}},
            {"poses", Json::array()}, {"equipment", Json::array()}};
        for (const auto &pose : contract.poses)
            model["poses"].push_back({{"key", pose}, {"layers", {{{"art", {{"image", "art:body"}}}, {"position", {2, 3}}}}}});
        for (const auto &fit : contract.equipment) {
            Json entry = {{"item", fit.nativeItem}, {"pose", fit.pose}, {"part", fit.part}};
            if (std::ranges::find(contract.mayHide, fit) != contract.mayHide.end())
                entry["hidden"] = true;
            else
                entry["inventoryThumbnail"] = {4, 5, 8, 9};
            model["equipment"].push_back(std::move(entry));
        }
        manifest["models"].push_back(std::move(model));
        manifest["appearances"].push_back({{"id", "test:face" + std::to_string(face)}, {"version", 2}, {"nativeShadow", 4},
            {"name", "Synthetic copied file appearance"}, {"model", {{"id", ref.id}, {"version", ref.version}}},
            {"portraits", std::vector<Json>(56, {{"image", "art:portrait"}})},
            {"innBust", {{"image", "art:bust"}}}, {"creationBackground", {{"image", "art:room"}}}});
    }
    files.write(mm8::appearanceManifestPath, Blob::fromString(manifest.dump()));
    int calls = 0;
    const auto requirements = [&](const mm8::AppearanceModelRef &ref, int face) {
        ++calls;
        return makeMM8NativeAppearanceRequirements(GameTitle::MM8, ref, face, *pItemTable);
    };
    const auto catalog = mm8::loadAppearanceCatalog(files, GameTitle::MM8, requirements);
    EXPECT_EQ(calls, 4);
    EXPECT_EQ(catalog.registeredAppearances().size(), 4u);
    for (int face : {0, 20, 24, 28}) {
        const mm8::AppearanceModelRef ref{"test:rig" + std::to_string(face), 3};
        EXPECT_EQ(catalog.model(ref).equipment.size(),
            makeMM8NativeAppearanceRequirements(GameTitle::MM8, ref, face, *pItemTable).equipment.size());
    }
    manifest["models"][0]["equipment"].erase(0);
    files.write(mm8::appearanceManifestPath, Blob::fromString(manifest.dump()));
    EXPECT_THROW(mm8::loadAppearanceCatalog(files, GameTitle::MM8, requirements), Exception);
    EXPECT_EQ(catalog.registeredAppearances().size(), 4u);
}

GAME_TEST(MM8Paperdoll, NativeInventoryBoundaryClicksMatchTheDisplayedFirstAndLastCells) {
    createPaperdollHero(game);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    Item ring;
    mm8::setItemIdIntoNull(&ring, paperdollItemType(ITEM_TYPE_RING), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(hero.inventory.tryAdd({0, 0}, ring));
    ASSERT_TRUE(hero.inventory.tryAdd({13, 8}, ring));
    openPaperdollInventory(game);
    game.pressAndReleaseButton(BUTTON_LEFT, {6, 32}); // First cell edge: outside the inherited MM7 grid.
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(Pointi(0, 0)));
    EXPECT_TRUE(hero.inventory.entry(Pointi(13, 8)));
    EXPECT_EQ(pParty->pPickedItem.itemId, ring.itemId);
    pParty->takeHoldingItem();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {453, 319}); // Last cell edge: below the inherited MM7 grid.
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(Pointi(13, 8)));
    EXPECT_EQ(pParty->pPickedItem.itemId, ring.itemId);
}

GAME_TEST(MM8Paperdoll, NativeGridSwapsThePointedItemWhenTheHeldIconExtendsBeyondTheGrid) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    Item large;
    Item small;
    ItemId largeId = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_SINGLE_HANDED && pItemTable->itemSizes[id].h >= 4) {
            largeId = id;
            break;
        }
    ASSERT_NE(largeId, ITEM_NULL);
    mm8::setItemIdIntoNull(&large, largeId, std::to_underlying(ITEM_IDENTIFIED));
    mm8::setItemIdIntoNull(&small, paperdollItemType(ITEM_TYPE_RING), std::to_underlying(ITEM_IDENTIFIED));
    const auto context = mm8::liveInventoryContext();
    ASSERT_GE(context.definition(large.itemId).footprint.h, 4);
    ASSERT_TRUE(hero.inventory.tryAdd({0, 0}, large));
    ASSERT_TRUE(hero.inventory.tryAdd({13, 8}, small));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = charTapes.custom(0, [](const Character &character) { return character.inventory.size(); });
    openPaperdollInventory(game);
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {22, 144});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, large.itemId);
    game.pressAndReleaseButton(BUTTON_LEFT, {438, 304});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, small.itemId);
    EXPECT_TRUE(hero.inventory.find(large.itemId));
    EXPECT_FALSE(hero.inventory.find(small.itemId));
    const Sizei icon = engine->resources()->iconSize(small.GetIconName());
    const Pointi target = mapFromInventoryGrid({6, 4}, {6, 32}) + Pointi(itemOffset(icon.w), itemOffset(icon.h)) - mouse->pickedItemOffset;
    game.pressAndReleaseButton(BUTTON_LEFT, target);
    game.tick();
    EXPECT_EQ(held, tape(ITEM_NULL, large.itemId, small.itemId, ITEM_NULL));
    EXPECT_EQ(count, tape(2, 1, 2));
    ASSERT_TRUE(hero.inventory.entry(Pointi(6, 4)));
    EXPECT_EQ(hero.inventory.entry(Pointi(6, 4))->itemId, small.itemId);
}

GAME_TEST(MM8Paperdoll, NativeBodyClickRegionIncludesEquippedBootsBelowTheLegacyPanelBottom) {
    createPaperdollHero(game);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uCurrentFace = 0;
    const auto boots = equipPaperdollItem(&hero, ITEM_SLOT_BOOTS, paperdollItemType(ITEM_TYPE_BOOTS));
    ASSERT_TRUE(boots);
    const int index = boots.index();
    const ItemId item = boots->itemId;
    openPaperdollInventory(game);
    // The detail toggle recreates the figure button; returning must preserve the native lower click area.
    for (int i = 0; i < 2; ++i) {
        game.pressAndReleaseButton(BUTTON_LEFT, {615, 315});
        game.tick();
    }
    EXPECT_FALSE(ringscreenactive());
    for (int y = 367; y < 401; ++y)
        for (int x = 467; x < 640; ++x)
            EXPECT_EQ(mm8PaperdollItemAt({x, y}), -1); // Clipped equipment must not remain hoverable.
    std::optional<Pointi> foot;
    for (int y = 346; y < 367 && !foot; ++y)
        for (int x = 467; x < 640 && !foot; ++x)
            if (equipmentHitMap.query({x, y}, -1) == index)
                foot = Pointi(x, y);
    ASSERT_TRUE(foot) << "Expected native boot art below MM7's inherited 345px click region";
    game.pressAndReleaseButton(BUTTON_LEFT, *foot);
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_BOOTS));
    EXPECT_EQ(pParty->pPickedItem.itemId, item);
}

static GUIButton *characterDismissButton() {
    const auto found = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "CharacterWindow_Dismiss", &GUIButton::id);
    return found == pGUIWindow_CurrentMenu->vButtons.end() ? nullptr : *found;
}

GAME_TEST(MM8Paperdoll, CharacterRecordDismissConfirmsAndRetainsTheSelectedNativeMember) {
    createPaperdollHero(game);
    fillPaperdollParty();
    openPaperdollInventory(game);
    EXPECT_EQ(characterDismissButton(), nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    const size_t roster = pParty->pCharacters.rosterIdAt(4);
    auto &member = pParty->pCharacters[4];
    member.inventory.clear();
    member.health = 17;
    member.uSkillPoints = 12;
    const ItemId itemId = paperdollItemType(ITEM_TYPE_RING);
    Item item;
    mm8::setItemIdIntoNull(&item, itemId, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(member.inventory.tryAdd({13, 8}, item));
    ASSERT_NE(characterDismissButton(), nullptr);
    EXPECT_EQ(characterDismissButton()->rect.topLeft(), Pointi(520, 420));
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    EXPECT_EQ(characterDismissButton(), nullptr);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
    EXPECT_EQ(member.health, 17);
    EXPECT_EQ(member.uSkillPoints, 12);
    EXPECT_TRUE(member.inventory.find(itemId));
    EvtInstruction rehire(EVENT_Add);
    rehire.data.variable_descr.type = VAR_MM8_Players;
    rehire.data.variable_descr.value = roster;
    ASSERT_EQ(EvtInterpreter().executeInstruction(rehire).type, EVT_FLOW_NEXT);
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    EXPECT_EQ(&pParty->pCharacters[4], &member);
    EXPECT_TRUE(pParty->pCharacters[4].inventory.find(itemId));
}

GAME_TEST(MM8Paperdoll, CharacterRecordDismissRejectsStaleSelectionAndRechecksCombatAtConfirmation) {
    createPaperdollHero(game);
    fillPaperdollParty();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    ASSERT_NE(characterDismissButton(), nullptr);
    const unsigned int oldToken = characterDismissButton()->msg_param;
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
    game.tick();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_MM8DismissCharacter, oldToken);
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u); // Previous member's confirmation cannot dismiss this one.
    pTurnEngine->Start();
    pParty->bTurnBasedModeOn = true;
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u);
    pTurnEngine->End(false);
    pParty->bTurnBasedModeOn = false;
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 5u); // Refusal cleared the old confirmation.
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    EXPECT_EQ(pParty->pCharacters.size(), 4u);
    EXPECT_EQ(pParty->activeCharacterIndex(), 0);
    EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
}

GAME_TEST(MM8Paperdoll, DISABLED_InventorySpellCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createPaperdollHero(game);
    auto &hero = pParty->pCharacters[0];
    hero.mana = 100;
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_WATER_RECHARGE_ITEM); // Declared learned spell for the inventory-target capture.
    hero.inventory.clear();
    hero.uCurrentFace = 4;
    GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
    Item wand;
    mm8::setItemIdIntoNull(&wand, paperdollItemType(ITEM_TYPE_WAND), std::to_underlying(ITEM_IDENTIFIED));
    wand.numCharges = 1;
    wand.maxCharges = 10;
    ASSERT_TRUE(hero.inventory.tryAdd({0, 0}, wand));
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_WATER_RECHARGE_ITEM), 0);
    game.tick(2);
    ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

namespace appearance_profile {

static constexpr std::string_view primaryName = "save000.mm8";

static int face() {
    const char *value = std::getenv("MM8_APPEARANCE_PROFILE_FACE");
    if (!value || std::string_view(value) == "0")
        return 0;
    if (std::string_view(value) == "1")
        return 1;
    throw Exception("Appearance profile fixture supports only its two explicit face variants");
}

class Environment {
 public:
    explicit Environment(EngineController &game) : _game(game), _damage(engine->config->debug.NoDamage.value()) {
        game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
        engine->config->debug.NoDamage.setValue(true); // Storage/input isolation, not combat acceptance.
    }
    ~Environment() {
        _game.goToMainMenu();
        engine->config->debug.NoDamage.setValue(_damage);
    }
 private:
    EngineController &_game;
    bool _damage;
};

static void writePack(FileSystem &files, const mm8::AppearanceCatalog &catalog, int nativeTemplate) {
    Json manifest = {{"version", 1}, {"game", "mm8"}, {"assets", Json::array()},
        {"models", Json::array()}, {"appearances", Json::array()}};
    std::set<std::string> images;
    const auto binding = [&](const mm8::AppearanceImageBinding &art) {
        if (art.fallback)
            throw Exception("Appearance profile fixture expects present primary art");
        images.insert(art.image);
        return Json{{"image", art.image}};
    };
    const auto layers = [&](const std::vector<mm8::AppearanceImageLayer> &source) {
        Json result = Json::array();
        for (const auto &layer : source)
            result.push_back({{"art", binding(layer.art)}, {"position", {layer.position.x, layer.position.y}},
                {"rectangularHit", layer.rectangularHit}});
        return result;
    };
    std::set<std::string> models;
    for (const auto &identity : catalog.registeredAppearances()) {
        const auto &definition = *catalog.resolve(identity);
        Json portraits = Json::array();
        for (const auto &image : definition.portraits)
            portraits.push_back(binding(image));
        manifest["appearances"].push_back({{"id", identity.appearance->id}, {"version", identity.appearance->version},
            {"nativeShadow", identity.nativeShadow}, {"name", definition.name},
            {"model", {{"id", definition.model.id}, {"version", definition.model.version}}}, {"portraits", portraits},
            {"innBust", binding(definition.innBust)}, {"creationBackground", binding(definition.creationBackground)}});
        if (!models.insert(definition.model.id).second)
            continue;
        const auto &source = catalog.model(definition.model);
        Json model = {{"id", source.identity.id}, {"version", source.identity.version}, {"nativeTemplate", nativeTemplate},
            {"canvas", {source.canvas.w, source.canvas.h}}, {"poses", Json::array()}, {"equipment", Json::array()}};
        for (const auto &pose : source.poses)
            model["poses"].push_back({{"key", pose.key}, {"layers", layers(pose.layers)}});
        for (const auto &fit : source.equipment) {
            Json row = {{"item", fit.key.nativeItem}, {"pose", fit.key.pose}, {"part", fit.key.part}};
            if (fit.hidden) {
                row["hidden"] = true;
            } else if (fit.inventoryThumbnail) {
                const auto &rect = *fit.inventoryThumbnail;
                row["inventoryThumbnail"] = {rect.x, rect.y, rect.w, rect.h};
            } else {
                row["layers"] = layers(fit.layers);
            }
            model["equipment"].push_back(std::move(row));
        }
        manifest["models"].push_back(std::move(model));
    }
    int index = 0;
    for (const auto &id : images) {
        const std::string path = fmt::format("image-{:03}.png", index++);
        manifest["assets"].push_back({{"id", id}, {"path", path}});
        files.write("mods/mm8/appearances/" + path, png::encode(catalog.image({id, std::nullopt})));
    }
    files.write(mm8::appearanceManifestPath, Blob::fromString(manifest.dump()));
}

static void chooseAndCreate(EngineController &game) {
    openRegisteredCreation(game);
    game.pressGuiButton("PartyCreation_FacePrev");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).mm8Appearance, RegisteredPaperdollFixture::choice());
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).classType, CLASS_MM8_KNIGHT);
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).uCurrentFace, face());
    if (face() == 1) {
        game.pressGuiButton("PartyCreation_VoiceNext");
        game.tick();
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).GetSexByVoice(), SEX_FEMALE);
        game.pressGuiButton("PartyCreation_VoiceDefault");
        game.tick();
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).uVoiceID, 0);
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).uSex, SEX_FEMALE);
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    auto &hero = pParty->pCharacters.rosterAt(0);
    for (Skill skill : {SKILL_SHIELD, SKILL_BOW}) {
        int option = -1;
        for (int index = 0; index < 9; ++index)
            if (hero.GetSkillIdxByOrder(index + 4) == skill)
                option = index;
        ASSERT_GE(option, 0);
        game.pressGuiButton(fmt::format("PartyCreation_Skill{}", option));
        game.tick();
    }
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void equipStartingItem(EngineController &game, ItemType type, ItemSlot slot) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    auto entries = hero.inventory.entries();
    const auto found = std::ranges::find_if(entries, [type](auto entry) {
        return entry.zone() == INVENTORY_ZONE_GRID && entry->type() == type;
    });
    ASSERT_NE(found, entries.end());
    const auto entry = *found;
    const ItemId id = entry->itemId;
    const auto cell = entry.geometry().topLeft();
    game.pressAndReleaseButton(BUTTON_LEFT, {6 + cell.x * 32 + 16, 32 + cell.y * 32 + 16});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(hero.inventory.entry(slot));
    EXPECT_EQ(hero.inventory.entry(slot)->itemId, id);
}

static void assertState() {
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(hero.name, "a");
    EXPECT_EQ(hero.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(hero.uCurrentFace, face());
    EXPECT_EQ(hero.uVoiceID, 0);
    EXPECT_EQ(hero.uSex, mm8::portraitRules().sexes[face()]);
    EXPECT_EQ(hero.health, 19);
    EXPECT_EQ(hero.mm8Appearance, RegisteredPaperdollFixture::choice());
    for (ItemSlot slot : {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_ARMOUR, ITEM_SLOT_OFF_HAND, ITEM_SLOT_RING1})
        ASSERT_TRUE(hero.inventory.entry(slot));
    const auto main = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(main->mm8RawRecord);
    EXPECT_EQ(main->maxCharges, 71);
    EXPECT_EQ(main->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 0x6d);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

static void refuse(EngineController &game, TestController &test, CommonTapeRecorder &tapes, std::string_view listedReason) {
    const auto files = profileSaveFiles();
    const Blob backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const MM8StagedSession native(backup, engine->_mm8SessionResources->view());
    ASSERT_FALSE(native.party().pCharacters.rosterAt(0).mm8Appearance);
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, primaryName, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    EXPECT_EQ(found->refusal, listedReason);
    const auto before = std::make_unique<Party>(*pParty);
    const auto generation = mm8SessionBackingGeneration();
    const auto lastLoaded = engine->_lastLoadedSaveFileName;
    auto texts = tapes.allGUIWindowsText();
    auto screen = tapes.screen();
    auto menu = tapes.custom([] { return GetCurrentMenuID(); });
    auto pending = tapes.custom([] { return engine->_mm8SessionRestore != nullptr; });
    auto backing = tapes.custom([] { return mm8SessionBackingGeneration(); });
    auto loaded = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    test.startTaping();
    game.tick();
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick();
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, primaryName);
    game.pressGuiButton("LoadMenu_Load");
    if (listedReason.empty()) {
        for (int frame = 0; frame < 8 && GetCurrentMenuID() != MENU_MAIN; ++frame)
            game.tick();
    } else {
        game.tick(3); // A load request can set the loading screen on the following frame.
    }
    test.stopTaping();
    if (listedReason.empty()) {
        EXPECT_EQ(menu.back(), MENU_MAIN);
    } else {
        EXPECT_CONTAINS(texts.flatten(), std::string(listedReason));
        EXPECT_MISSES(texts.flatten(), localization->str(LSTR_LOADING));
        EXPECT_EQ(screen, tape(SCREEN_LOADGAME));
        EXPECT_EQ(menu, tape(MENU_SAVELOAD));
    }
    EXPECT_EQ(pending, tape(false));
    EXPECT_EQ(backing, tape(generation));
    EXPECT_EQ(loaded, tape(lastLoaded));
    EXPECT_EQ(pParty->pos, before->pos);
    EXPECT_EQ(pParty->playing_time, before->playing_time);
    EXPECT_EQ(pParty->GetGold(), before->GetGold());
    ASSERT_EQ(pParty->pCharacters.rosterSize(), before->pCharacters.rosterSize());
    for (size_t index = 0; index < before->pCharacters.rosterSize(); ++index) {
        const auto &old = before->pCharacters.rosterAt(index);
        const auto &current = pParty->pCharacters.rosterAt(index);
        EXPECT_EQ(current.mm8Appearance, old.mm8Appearance);
        EXPECT_EQ(current.health, old.health);
        EXPECT_EQ(current.mana, old.mana);
        EXPECT_TRUE(mm8::sameQuestInventorySource(current.inventory, old.inventory));
    }
    EXPECT_EQ(profileSaveFiles(), files);
}

} // namespace appearance_profile

GAME_TEST(MM8AppearanceProfile, DISABLED_ExportPack) {
    ASSERT_FALSE(mm8::startupSessionProfile());
    namespace fs = std::filesystem;
    const char *path = std::getenv("MM8_APPEARANCE_EXPORT_ROOT");
    ASSERT_NE(path, nullptr);
    const fs::path root(path);
    ASSERT_EQ(root, fs::canonical(root));
    ASSERT_EQ(root.parent_path(), fs::canonical(fs::temp_directory_path()));
    ASSERT_TRUE(root.filename().string().starts_with("mm8-session-profile-"));
    ASSERT_EQ(fs::status(root).permissions() & (fs::perms::group_all | fs::perms::others_all), fs::perms::none);
    int entries = 0;
    for (const auto &entry : fs::directory_iterator(root)) {
        ASSERT_EQ(entry.path().filename(), ".codex-mm8-disposable-profile");
        ASSERT_TRUE(fs::is_regular_file(entry.symlink_status()));
        std::ifstream marker(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(marker), std::istreambuf_iterator<char>()};
        ASSERT_EQ(text, "disposable-mm8-session-profile-v1\n");
        ++entries;
    }
    ASSERT_EQ(entries, 1);
    const int face = appearance_profile::face();
    const int nativeTemplate = face == 1 ? 1 : 20;
    RegisteredPaperdollFixture fixture(game, {.wireFace = face, .templateFace = nativeTemplate, .creationEquipment = true});
    NativeFileSystem files(Path(root.string()));
    appearance_profile::writePack(files, *engine->_mm8SessionResources->view().appearances, nativeTemplate);
}

GAME_TEST(MM8AppearanceProfile, DISABLED_WriteProfile) {
    appearance_profile::Environment environment(game);
    ASSERT_NE(engine->_mm8SessionResources->view().appearances, nullptr);
    ASSERT_EQ(engine->_mm8SessionResources->view().appearances->registeredAppearances().size(), 1);
    createClassProfileHero(game);
    saveClassProfile(game, true); // An older native-only backup must never replace the later registered character.
    const Blob baseline = Blob::copy(ufs->read("saves/save000.mm8"));
    game.goToMainMenu();
    appearance_profile::chooseAndCreate(game);
    openPaperdollInventory(game);
    for (const auto &[type, slot] : std::array{std::pair{ITEM_TYPE_SINGLE_HANDED, ITEM_SLOT_MAIN_HAND},
            std::pair{ITEM_TYPE_ARMOUR, ITEM_SLOT_ARMOUR}, std::pair{ITEM_TYPE_SHIELD, ITEM_SLOT_OFF_HAND},
            std::pair{ITEM_TYPE_RING, ITEM_SLOT_RING1}})
        appearance_profile::equipStartingItem(game, type, slot);
    game.goToGame();
    auto &hero = pParty->pCharacters.rosterAt(0);
    hero.health = 19; // Explicit wound and opaque-item fixture, not a combat or acquisition claim.
    auto main = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    main->maxCharges = 71;
    main->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
    main->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0x6d);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto row = std::ranges::find(slots, appearance_profile::primaryName, &SavegameSlot::fileName);
    ASSERT_NE(row, slots.end());
    game.pressGuiButton(fmt::format("SaveMenu_Slot{}", row - slots.begin()));
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, appearance_profile::primaryName);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, appearance_profile::primaryName);
    appearance_profile::assertState();
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), baseline.str());
    const MM8StagedSession native(baseline, engine->_mm8SessionResources->view());
    EXPECT_FALSE(native.party().pCharacters.rosterAt(0).mm8Appearance);
}

GAME_TEST(MM8AppearanceProfile, DISABLED_ContinueProfile) {
    appearance_profile::Environment environment(game);
    const Blob primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    loadClassProfile(game, "save000.mm8");
    appearance_profile::assertState();
    openPaperdollInventory(game);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    const int owner = hero.inventory.entry(ITEM_SLOT_MAIN_HAND).index();
    const auto original = *hero.inventory.entry(owner)->mm8RawRecord;
    game.pressAndReleaseButton(BUTTON_LEFT, registeredPaperdollHit(owner));
    game.tick();
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
    for (size_t offset = 0; offset < MM8ItemRecord::byteSize; ++offset)
        if (offset != std::to_underlying(MM8ItemByte::BODY_SLOT))
            EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->bytes()[offset], original.bytes()[offset]) << offset;
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_TRUE(std::ranges::equal(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->mm8RawRecord->bytes(), original.bytes()));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    appearance_profile::assertState();
    const MM8StagedSession retained(ufs->read("saves/quicksave0.mm8"), engine->_mm8SessionResources->view());
    EXPECT_EQ(retained.party().pCharacters.rosterAt(0).mm8Appearance, RegisteredPaperdollFixture::choice());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8AppearanceProfile, DISABLED_VerifyRetainedProfile) {
    appearance_profile::Environment environment(game);
    const Blob quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    appearance_profile::assertState();
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
}

GAME_TEST(MM8AppearanceProfile, DISABLED_RefuseRequiredProvider) {
    // A missing appearance pack must leave the refused save visible and must not substitute its older native backup.
    appearance_profile::Environment environment(game);
    const std::string reason = profileSlotRefusal(appearance_profile::primaryName);
    ASSERT_EQ(reason, "MM8 save needs appearance 'test:render-face' version 2 for 'mm8:roster-0', "
        "and no loaded appearance pack defines it");
    appearance_profile::refuse(game, test, tapes, reason);
}

GAME_TEST(MM8AppearanceProfile, DISABLED_RefuseRenderedFit) {
    // A structurally valid model with an incompatible equipped-item fit must refuse through the Load menu.
    appearance_profile::Environment environment(game);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto structural = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    ASSERT_TRUE(structural);
    EXPECT_FALSE(structural->fromBackup);
    EXPECT_TRUE(structural->session->party().pCharacters.rosterAt(0).mm8Appearance);
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources,
        [&](const MM8StagedSession &candidate) { validateMM8AppearanceParty(candidate.party(), resources); }), mm8::SessionCompatibilityError);
    appearance_profile::refuse(game, test, tapes, "");
}

GAME_TEST(MM8AppearanceProfile, DISABLED_CaptureLoadedProfile) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    appearance_profile::Environment environment(game);
    const char *capture = std::getenv("MM8_APPEARANCE_PROFILE_CAPTURE_PATH");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    loadClassProfile(game, "quicksave0.mm8");
    appearance_profile::assertState();
    openPaperdollInventory(game);
    writeOffscreenCapture(capture, drawOffscreenGameFrame(game, true));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}

namespace appearance_version {

static constexpr std::string_view faceId = "test:render-face";
static constexpr std::string_view modelId = "test:render-model";

static mm8::AppearanceSelection choice(uint32_t appearance, uint32_t model) {
    return {{std::string(faceId), appearance}, {std::string(modelId), model}};
}

static void assertProvider(uint32_t appearance, uint32_t model) {
    ASSERT_TRUE(ufs->exists(mm8::appearanceManifestPath));
    const auto *catalog = engine->_mm8SessionResources->view().appearances;
    ASSERT_NE(catalog, nullptr);
    const auto *look = catalog->findAppearance(faceId);
    const auto *shape = catalog->findModel(modelId);
    ASSERT_NE(look, nullptr);
    ASSERT_NE(shape, nullptr);
    EXPECT_EQ(look->identity.appearance, choice(appearance, model).appearance);
    EXPECT_EQ(look->model, choice(appearance, model).model);
    EXPECT_EQ(look->compatibleVersions, std::vector<uint32_t>{2});
    EXPECT_EQ(shape->identity, choice(appearance, model).model);
    EXPECT_EQ(shape->compatibleVersions, std::vector<uint32_t>{3});
}

static mm8::AppearanceSelection savedSelection(std::string_view file) {
    // The file's own bytes, before staging moves compatible versions to the loaded ones.
    MM8SaveEnvelope packet;
    deserialize(ufs->read(fmt::format("saves/{}", file)), &packet);
    MM8AppearanceState state;
    decodeMM8AppearanceState(packet.read(MM8_APPEARANCE_STATE_ENTRY), GameTitle::MM8, &state);
    const auto row = std::ranges::find(state.characters, "mm8:roster-0", &MM8AppearanceBinding::instanceId);
    if (row == state.characters.end() || !row->current.selection)
        throw Exception("Save '{}' has no registered appearance for its first hero", file);
    return *row->current.selection;
}

static void assertHero(uint32_t appearance, uint32_t model) {
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(hero.name, "a");
    EXPECT_EQ(hero.classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(hero.uCurrentFace, appearance_profile::face());
    EXPECT_EQ(hero.health, 19);
    EXPECT_EQ(hero.mm8Appearance, choice(appearance, model));
}

} // namespace appearance_version

GAME_TEST(MM8AppearanceVersionProfile, DISABLED_MigrateVersion) {
    // Raising an appearance's and its model's versions made every save with that look unloadable. A pack that lists the
    // saved versions as compatible now loads the hero as saved, and only the next save rewrites the file.
    appearance_profile::Environment environment(game);
    appearance_version::assertProvider(3, 4);
    const auto before = profileSaveFiles();
    ASSERT_TRUE(before.contains("autosave.mm8"));
    ASSERT_EQ(appearance_version::savedSelection("save000.mm8"), appearance_version::choice(2, 3));
    loadClassProfile(game, "save000.mm8");
    appearance_version::assertHero(3, 4);
    EXPECT_EQ(profileSaveFiles(), before);
    auto look = tapes.custom([] { return pParty->pCharacters.rosterAt(0).mm8Appearance; });
    auto backup = tapes.custom([&before] { return ufs->read("saves/save000.mm8.bak").str() == before.at("save000.mm8"); });
    test.startTaping();
    game.tick();
    saveClassProfile(game, false);
    test.stopTaping();
    EXPECT_EQ(look, tape(std::optional(appearance_version::choice(3, 4))));
    EXPECT_EQ(backup, tape(false, true));
    const auto after = profileSaveFiles();
    EXPECT_EQ(after.at("save000.mm8.bak"), before.at("save000.mm8"));
    EXPECT_EQ(after.at("autosave.mm8"), before.at("autosave.mm8"));
    EXPECT_EQ(appearance_version::savedSelection("save000.mm8"), appearance_version::choice(3, 4));
    EXPECT_EQ(appearance_version::savedSelection("save000.mm8.bak"), appearance_version::choice(2, 3));
    appearance_version::assertHero(3, 4);
}

GAME_TEST(MM8AppearanceVersionProfile, DISABLED_RefuseVersion) {
    // An appearance pack that accepts the backup's versions but not the primary's refuses the slot instead of loading
    // the older backup.
    appearance_profile::Environment environment(game);
    appearance_version::assertProvider(4, 5);
    const auto files = profileSaveFiles();
    ASSERT_EQ(appearance_version::savedSelection("save000.mm8"), appearance_version::choice(3, 4));
    const MM8StagedSession olderBackup(Blob::fromString(files.at("save000.mm8.bak")), engine->_mm8SessionResources->view());
    ASSERT_EQ(olderBackup.party().pCharacters.rosterAt(0).mm8Appearance, appearance_version::choice(4, 5));
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    EXPECT_EQ(loadMenuRefusal("save000.mm8"), profileSlotRefusal("save000.mm8"));
    EXPECT_EQ(loadMenuRefusal("autosave.mm8"), std::string());
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "MM8 save needs appearance 'test:render-face' version 3 for 'mm8:roster-0'. "
        "The loaded appearance pack has version 4, which does not accept saves made with version 3");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8AppearanceVersionProfile, DISABLED_RefuseRemovedPack) {
    // Saves whose appearance pack was removed are refused with the appearance they need, and keep their files.
    appearance_profile::Environment environment(game);
    ASSERT_FALSE(ufs->exists(mm8::appearanceManifestPath));
    ASSERT_NE(engine->_mm8SessionResources->view().appearances, nullptr);
    EXPECT_EQ(engine->_mm8SessionResources->view().appearances->findAppearance(appearance_version::faceId), nullptr);
    const auto files = profileSaveFiles();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    for (std::string_view slot : {"autosave.mm8", "save000.mm8"})
        EXPECT_EQ(loadMenuRefusal(slot), profileSlotRefusal(slot)) << slot;
    EXPECT_EQ(profileSlotRefusal("save000.mm8"), "MM8 save needs appearance 'test:render-face' version 3 for 'mm8:roster-0', "
        "and no loaded appearance pack defines it");
    EXPECT_EQ(profileSlotRefusal("autosave.mm8"), "MM8 save needs appearance 'test:render-face' version 2 for 'mm8:roster-0', "
        "and no loaded appearance pack defines it");
    game.goToMainMenu();
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8AppearanceVersionProfile, DISABLED_VerifyVersion) {
    // An upgraded save loads in a fresh process with the look it was saved with, and loading leaves its files alone.
    appearance_profile::Environment environment(game);
    appearance_version::assertProvider(3, 4);
    const auto files = profileSaveFiles();
    loadClassProfile(game, "save000.mm8");
    appearance_version::assertHero(3, 4);
    EXPECT_EQ(profileSaveFiles(), files);
}

GAME_TEST(MM8AppearanceRendering, RequiredPortraitProviderWinsOverOptionalArtAndStillRefusesMissingModels) {
    RegisteredPaperdollFixture fixture(game);
    auto &hero = pParty->pCharacters[4];
    private_mm8_test::Files optional;
    optional.write(*pParty, pParty->pCharacters.rosterIdAt(4), "normal", private_mm8_test::hurtColor);
    fixture.select();
    auto *required = registeredMM8Portrait(hero, 0);
    ASSERT_NE(required, nullptr);
    EXPECT_NE(required->rgba()[40][29], private_mm8_test::hurtColor);
    EXPECT_EQ(optionalMM8Portrait(hero), nullptr); // Required provider owns all frames, even with valid optional art.
    hero.mm8Appearance->model.version++;
    EXPECT_THROW(optionalMM8Portrait(hero), Exception);
    optional.setEnabled(false);
    EXPECT_THROW(optionalMM8Portrait(hero), Exception); // Disabling cosmetics never bypasses required admission.
    hero.mm8Appearance = RegisteredPaperdollFixture::choice();
    {
        auto previous = std::move(engine->_mm8SessionResources);
        MM_AT_SCOPE_EXIT(engine->_mm8SessionResources = std::move(previous));
        EXPECT_THROW(optionalMM8Portrait(hero), Exception);
    }
    EXPECT_EQ(optionalMM8Portrait(hero), nullptr);
}
