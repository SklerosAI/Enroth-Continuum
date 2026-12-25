#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8AppearanceScene.h"

#include "Utility/Exception.h"

namespace {

struct Provider {
    RgbaImage portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    RgbaImage bust = RgbaImage::solid(Color(80, 90, 100), 63, 73);
    RgbaImage background = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    RgbaImage body = RgbaImage::solid(Color(200, 100, 50), 4, 6);
    RgbaImage gear = RgbaImage::solid(Color(90, 100, 110), 4, 6);
    RgbaImage overlay = RgbaImage::solid(Color(), 4, 6);
    mm8::AppearanceModelRef rig{"test:rig", 3};
    mm8::AppearanceIdentity identity{24, mm8::AppearanceRef{"test:hero", 2}};
    mm8::AppearanceModelRequirements contract{rig, {"background", "jewelry-background", "body", "right-free", "right-holding",
        "left-free", "left-two-handed", "left-closed", "right-fingers"}, {}};
    mm8::AppearanceModelDefinition model{rig, {32, 40}, {}, {}};

    Provider() {
        gear[0][0] = Color();
        overlay[1][1] = Color(1, 2, 3, 1);
        for (const auto &pose : contract.poses)
            model.poses.push_back({pose, {{{"art:body", std::nullopt}, {8, 10}}}});
        add(1, "right-holding", "main-hand");
        add(2, "left-closed", "off-hand");
        add(3, "body", "stored-bow");
        add(4, "body", "armor");
        add(4, "right-holding", "sleeve");
        add(4, "right-free", "sleeve");
        add(5, "body", "boots");
        add(6, "body", "belt");
        add(7, "body", "cloak-back");
        add(7, "body", "cloak-front");
        add(7, "body", "cloak-collar");
        add(8, "body", "helmet");
        add(9, "jewelry-background", "gauntlets");
        add(10, "jewelry-background", "amulet");
        for (int i = 1; i <= 6; ++i)
            add(11, "jewelry-background", "ring-" + std::to_string(i));
        add(12, "right-holding", "main-hand");
        add(13, "left-closed", "off-hand");
    }

    void add(int item, std::string pose, std::string part) {
        const mm8::AppearanceFitKey key{item, std::move(pose), std::move(part)};
        contract.equipment.push_back(key);
        model.equipment.push_back({key, {{{"art:gear", std::nullopt}, {8, 10}}}});
    }

    mm8::AppearanceEquipmentFit &fit(int item, std::string_view pose, std::string_view part) {
        return *std::ranges::find_if(model.equipment, [&](const auto &fit) {
            return fit.key.nativeItem == item && fit.key.pose == pose && fit.key.part == part;
        });
    }

    mm8::AppearanceCatalog catalog() const {
        const std::array<mm8::AppearanceAssetInput, 6> assets = {{{"art:portrait", portrait}, {"art:bust", bust},
            {"art:background", background}, {"art:body", body}, {"art:gear", gear}, {"art:overlay", overlay}}};
        mm8::AppearanceDefinition definition;
        definition.identity = identity;
        definition.name = "Independent model with a dragon wire shadow";
        definition.model = rig;
        definition.portraits.fill({"art:portrait", std::nullopt});
        definition.innBust = {"art:bust", std::nullopt};
        definition.creationBackground = {"art:background", std::nullopt};
        return {GameTitle::MM8, std::array{definition}, std::array{model}, std::array{contract}, assets};
    }

    mm8::AppearanceScene scene(std::span<const mm8::AppearanceEquippedItem> equipment = {}, bool jewelry = false) const {
        return mm8::makeAppearanceScene(catalog(), identity, rig, equipment, jewelry);
    }
};

std::vector<std::string> roles(const mm8::AppearanceScene &scene) {
    std::vector<std::string> result;
    for (const auto &layer : scene.layers)
        result.push_back(layer.equipment ? std::to_string(layer.equipment->nativeItem) + ":" + layer.pose + ":" + layer.part : layer.pose);
    return result;
}

constexpr mm8::AppearanceEquippedItem sword{ITEM_SLOT_MAIN_HAND, 1, 17, ITEM_TYPE_SINGLE_HANDED};
constexpr mm8::AppearanceEquippedItem shield{ITEM_SLOT_OFF_HAND, 2, 23, ITEM_TYPE_SHIELD};
constexpr mm8::AppearanceEquippedItem twoHanded{ITEM_SLOT_MAIN_HAND, 12, 99, ITEM_TYPE_TWO_HANDED};
constexpr mm8::AppearanceEquippedItem offhand{ITEM_SLOT_OFF_HAND, 13, 101, ITEM_TYPE_SINGLE_HANDED};

} // namespace

UNIT_TEST(MM8AppearanceScene, FullEquipmentFollowsNativeOcclusionOrderWithExactPhysicalOwners) {
    Provider source;
    const std::array<mm8::AppearanceEquippedItem, 8> equipment = {{
        {ITEM_SLOT_HELMET, 8, 41, ITEM_TYPE_HELMET}, {ITEM_SLOT_CLOAK, 7, 39, ITEM_TYPE_CLOAK}, shield,
        {ITEM_SLOT_BELT, 6, 37, ITEM_TYPE_BELT}, sword, {ITEM_SLOT_BOOTS, 5, 35, ITEM_TYPE_BOOTS},
        {ITEM_SLOT_ARMOUR, 4, 31, ITEM_TYPE_ARMOUR}, {ITEM_SLOT_BOW, 3, 25, ITEM_TYPE_BOW}}};
    const auto scene = source.scene(equipment);
    EXPECT_EQ(roles(scene), (std::vector<std::string>{"background", "3:body:stored-bow", "7:body:cloak-back", "body",
        "right-holding", "left-closed", "4:body:armor", "4:right-holding:sleeve", "5:body:boots", "6:body:belt",
        "7:body:cloak-front", "8:body:helmet", "7:body:cloak-collar", "1:right-holding:main-hand", "right-fingers", "2:left-closed:off-hand"}));
    for (const auto &layer : scene.layers) {
        if (!layer.equipment)
            continue;
        const auto owner = std::ranges::find(equipment, layer.equipment->slot, &mm8::AppearanceEquippedItem::slot);
        ASSERT_NE(owner, equipment.end());
        EXPECT_EQ(*layer.equipment, *owner);
    }
    auto reversed = equipment;
    std::ranges::reverse(reversed);
    EXPECT_EQ(roles(source.scene(reversed)), roles(scene));
}

UNIT_TEST(MM8AppearanceScene, BareTwoHandedShieldAndDualWieldChooseCompleteArmPoses) {
    Provider source;
    EXPECT_EQ(roles(source.scene()), (std::vector<std::string>{"background", "body", "right-free", "left-free"}));
    EXPECT_EQ(roles(source.scene(std::array{twoHanded})), (std::vector<std::string>{
        "background", "body", "right-holding", "left-two-handed", "12:right-holding:main-hand", "right-fingers"}));
    EXPECT_EQ(roles(source.scene(std::array{sword, offhand})), (std::vector<std::string>{
        "background", "body", "right-holding", "1:right-holding:main-hand", "right-fingers", "13:left-closed:off-hand", "left-closed"}));
    EXPECT_EQ(roles(source.scene(std::array{shield})), (std::vector<std::string>{
        "background", "body", "right-free", "left-closed", "2:left-closed:off-hand"}));
}

UNIT_TEST(MM8AppearanceScene, JewelryUsesAllSixRingOwnersAndValidatesFitsOutsideTheDetailView) {
    Provider source;
    std::vector<mm8::AppearanceEquippedItem> items = {{ITEM_SLOT_AMULET, 10, 2, ITEM_TYPE_AMULET},
        {ITEM_SLOT_GAUNTLETS, 9, 3, ITEM_TYPE_GAUNTLETS}};
    for (int i = 0; i < 6; ++i)
        items.push_back({static_cast<ItemSlot>(std::to_underlying(ITEM_SLOT_RING1) + i), 11, 5 + i, ITEM_TYPE_RING});
    EXPECT_EQ(source.scene(items).layers.size(), 4);
    const auto scene = source.scene(items, true);
    ASSERT_EQ(scene.layers.size(), 13);
    for (int i = 0; i < 6; ++i) {
        EXPECT_EQ(scene.layers[5 + i].part, "ring-" + std::to_string(i + 1));
        ASSERT_TRUE(scene.layers[5 + i].equipment);
        EXPECT_EQ(scene.layers[5 + i].equipment->inventoryIndex, 5 + i);
    }
    EXPECT_EQ(scene.layers[11].part, "amulet");
    EXPECT_EQ(scene.layers[12].part, "gauntlets");
    const auto missing = [](const auto &key) { return key.nativeItem == 11 && key.part == "ring-6"; };
    std::erase_if(source.contract.equipment, missing);
    std::erase_if(source.model.equipment, [&](const auto &fit) { return missing(fit.key); });
    EXPECT_THROW((void)source.scene(items, false), Exception);
}

UNIT_TEST(MM8AppearanceScene, PickingUsesTopmostFaintAlphaAndExplicitRectangleOwnership) {
    Provider source;
    auto &fit = source.fit(13, "left-closed", "off-hand");
    fit.layers[0].art.image = "art:overlay";
    const auto scene = source.scene(std::array{sword, offhand});
    EXPECT_EQ(scene.itemAt({9, 11}), offhand.inventoryIndex);
    EXPECT_EQ(scene.itemAt({10, 12}), sword.inventoryIndex);
    EXPECT_EQ(scene.itemAt({8, 10}), -1);
    EXPECT_EQ(scene.itemAt({2, 3}), -1);
    fit.layers[0].rectangularHit = true;
    EXPECT_EQ(source.scene(std::array{sword, offhand}).itemAt({8, 10}), offhand.inventoryIndex);
}

UNIT_TEST(MM8AppearanceScene, PickingClipsToTheLogicalCanvasAndKeepsDeclaredThumbnailTargets) {
    Provider source;
    auto &fit = source.fit(1, "right-holding", "main-hand");
    fit.layers[0].position = {-1, 38};
    const auto clipped = source.scene(std::array{sword});
    EXPECT_EQ(clipped.itemAt({0, 39}), sword.inventoryIndex);
    EXPECT_EQ(clipped.itemAt({-1, 39}), -1);
    EXPECT_EQ(clipped.itemAt({0, 40}), -1);
    fit.layers.clear();
    fit.inventoryThumbnail = Recti(10, 10, 10, 12);
    const auto thumbnail = source.scene(std::array{sword});
    EXPECT_EQ(thumbnail.itemAt({10, 10}), sword.inventoryIndex);
    EXPECT_EQ(thumbnail.itemAt({19, 21}), sword.inventoryIndex);
    EXPECT_EQ(thumbnail.itemAt({20, 21}), -1);
    EXPECT_EQ(thumbnail.itemAt({19, 22}), -1);
    EXPECT_TRUE(std::ranges::any_of(thumbnail.layers, [](const auto &layer) {
        return layer.equipment && std::holds_alternative<Recti>(layer.content);
    }));
}

UNIT_TEST(MM8AppearanceScene, ExplicitHiddenSublayersKeepTheirVisibleEquipmentRemovable) {
    Provider source;
    const auto key = source.fit(4, "right-free", "sleeve").key;
    source.contract.mayHide.push_back(key);
    auto &fit = source.fit(4, "right-free", "sleeve");
    fit.layers.clear();
    fit.hidden = true;
    const mm8::AppearanceEquippedItem armor{ITEM_SLOT_ARMOUR, 4, 31, ITEM_TYPE_ARMOUR};
    const auto scene = source.scene(std::array{armor});
    EXPECT_EQ(roles(scene), (std::vector<std::string>{"background", "body", "right-free", "left-free", "4:body:armor"}));
    EXPECT_EQ(scene.itemAt({9, 11}), armor.inventoryIndex);
}

UNIT_TEST(MM8AppearanceScene, SceneRetainsItsProviderPixelsAndExactFallbackAfterTheInputDies) {
    std::optional<mm8::AppearanceScene> retained;
    {
        Provider source;
        auto &fit = source.fit(1, "right-holding", "main-hand");
        fit.layers[0].art = {"art:missing", "art:gear"};
        retained = source.scene(std::array{sword});
        source.gear.fill(Color());
    }
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->selection, (mm8::AppearanceSelection{{"test:hero", 2}, {"test:rig", 3}}));
    EXPECT_EQ(retained->itemAt({9, 11}), sword.inventoryIndex);
    const auto gear = std::ranges::find_if(retained->layers, [](const auto &layer) { return layer.equipment.has_value(); });
    ASSERT_NE(gear, retained->layers.end());
    const auto &binding = std::get<mm8::AppearanceImageLayer>(gear->content).art;
    EXPECT_TRUE(retained->catalog.usesFallback(binding));
    EXPECT_EQ(retained->catalog.image(binding)[1][1], Color(90, 100, 110));
}

UNIT_TEST(MM8AppearanceScene, InvalidEquipmentAndImpossibleHandsRefuseWithoutPublishingAPartialScene) {
    Provider source;
    for (const auto &invalid : std::array<mm8::AppearanceEquippedItem, 8>{{
        {ITEM_SLOT_INVALID, 1, 17, ITEM_TYPE_SINGLE_HANDED}, {static_cast<ItemSlot>(255), 1, 17, ITEM_TYPE_SINGLE_HANDED},
        {ITEM_SLOT_MAIN_HAND, 0, 17, ITEM_TYPE_SINGLE_HANDED}, {ITEM_SLOT_MAIN_HAND, 32768, 17, ITEM_TYPE_SINGLE_HANDED},
        {ITEM_SLOT_MAIN_HAND, 1, -1, ITEM_TYPE_SINGLE_HANDED}, {ITEM_SLOT_MAIN_HAND, 1, 32768, ITEM_TYPE_SINGLE_HANDED},
        {ITEM_SLOT_MAIN_HAND, 1, 17, ITEM_TYPE_RING}, {ITEM_SLOT_MAIN_HAND, 999, 17, ITEM_TYPE_SINGLE_HANDED}}})
        EXPECT_THROW((void)source.scene(std::array{invalid}), Exception);
    EXPECT_THROW((void)source.scene(std::array{sword, sword}), Exception);
    auto duplicate = shield;
    duplicate.inventoryIndex = sword.inventoryIndex;
    EXPECT_THROW((void)source.scene(std::array{sword, duplicate}), Exception);
    EXPECT_THROW((void)source.scene(std::array{twoHanded, shield}), Exception);
    const std::vector<mm8::AppearanceEquippedItem> tooMany(17, sword);
    EXPECT_THROW((void)source.scene(tooMany), Exception);
    EXPECT_EQ(source.scene(std::array{sword}).itemAt({9, 11}), sword.inventoryIndex);
}

UNIT_TEST(MM8AppearanceScene, RequiredIdentitiesNeverAliasNativeShadowsOrOtherProviderVersions) {
    Provider source;
    const auto catalog = source.catalog();
    auto identity = source.identity;
    identity.nativeShadow = 0;
    EXPECT_THROW((void)mm8::makeAppearanceScene(catalog, identity, source.rig, {}, false), Exception);
    identity = source.identity;
    identity.appearance->version++;
    EXPECT_THROW((void)mm8::makeAppearanceScene(catalog, identity, source.rig, {}, false), Exception);
    identity = source.identity;
    identity.appearance.reset();
    EXPECT_THROW((void)mm8::makeAppearanceScene(catalog, identity, source.rig, {}, false), Exception);
    EXPECT_THROW((void)mm8::makeAppearanceScene(catalog, source.identity, {"test:rig", 4}, {}, false), Exception);
    // A model's selected contract, rather than its dragon wire shadow, supplies the articulated equipment scene.
    EXPECT_EQ(source.scene(std::array{sword}).itemAt({9, 11}), sword.inventoryIndex);
}

UNIT_TEST(MM8AppearanceScene, HiddenFitsCannotMakeTheCurrentPhysicalOwnerDisappearBehindAnInactiveFit) {
    Provider source;
    auto &main = source.fit(1, "right-holding", "main-hand");
    main.layers.clear();
    main.hidden = true;
    source.contract.mayHide.push_back(main.key);
    source.add(1, "left-closed", "off-hand");
    EXPECT_THROW((void)source.scene(std::array{sword}), Exception);

    Provider armorSource;
    for (const auto *pose : {"body", "right-free"}) {
        auto &fit = armorSource.fit(4, pose, std::string_view(pose) == "body" ? "armor" : "sleeve");
        fit.layers.clear();
        fit.hidden = true;
        armorSource.contract.mayHide.push_back(fit.key);
    }
    const mm8::AppearanceEquippedItem armor{ITEM_SLOT_ARMOUR, 4, 31, ITEM_TYPE_ARMOUR};
    EXPECT_THROW((void)armorSource.scene(std::array{armor}), Exception);
    EXPECT_NO_THROW((void)armorSource.scene(std::array{armor, sword}));

    Provider rings;
    auto &ringFit = rings.fit(11, "jewelry-background", "ring-1");
    ringFit.layers.clear();
    ringFit.hidden = true;
    rings.contract.mayHide.push_back(ringFit.key);
    const mm8::AppearanceEquippedItem ring{ITEM_SLOT_RING1, 11, 7, ITEM_TYPE_RING};
    EXPECT_NO_THROW((void)rings.scene(std::array{ring}, false));
    EXPECT_THROW((void)rings.scene(std::array{ring}, true), Exception);

    Provider flat;
    flat.model.poses.resize(1);
    flat.contract.poses = {"background"};
    flat.model.equipment.clear();
    flat.contract.equipment.clear();
    flat.add(1, "background", "slot-1");
    flat.add(1, "background", "slot-2");
    auto &hidden = flat.fit(1, "background", "slot-2");
    hidden.layers.clear();
    hidden.hidden = true;
    flat.contract.mayHide.push_back(hidden.key);
    EXPECT_THROW((void)flat.scene(std::array{sword}), Exception);
}

UNIT_TEST(MM8AppearanceScene, UnsupportedSemanticContractsRefuseAndBackgroundModelsKeepCanonicalSlotOrder) {
    Provider source;
    source.model.equipment.clear();
    source.contract.equipment.clear();
    source.model.poses = {{"bare", {{{"art:body", std::nullopt}, {2, 3}}}}};
    source.contract.poses = {"bare"};
    EXPECT_THROW((void)source.scene(), Exception);
    source.model.poses[0].key = "background";
    source.contract.poses = {"background"};
    source.add(1, "background", "slot-2");
    source.add(2, "background", "slot-1");
    EXPECT_EQ(roles(source.scene(std::array{sword, shield})), (std::vector<std::string>{
        "background", "2:background:slot-1", "1:background:slot-2"}));
    source.model.poses.push_back({"jewelry-background", {{{"art:body", std::nullopt}, {2, 3}}}});
    source.contract.poses.push_back("jewelry-background");
    source.model.equipment.clear();
    source.contract.equipment.clear();
    source.add(11, "jewelry-background", "ring-1");
    const mm8::AppearanceEquippedItem ring{ITEM_SLOT_RING1, 11, 7, ITEM_TYPE_RING};
    EXPECT_EQ(roles(source.scene(std::array{ring}, true)), (std::vector<std::string>{
        "background", "jewelry-background", "11:jewelry-background:ring-1"}));
    EXPECT_THROW((void)source.scene(std::array{sword}), Exception);

    Provider unknown;
    unknown.add(1, "body", "invented-fit");
    EXPECT_THROW((void)unknown.scene(std::array{sword}), Exception);
}
