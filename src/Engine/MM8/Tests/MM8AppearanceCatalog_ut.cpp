#include <array>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8AppearanceCatalog.h"

#include "Utility/Exception.h"

namespace {

struct Provider {
    RgbaImage portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    RgbaImage bust = RgbaImage::solid(Color(80, 90, 100), 63, 73);
    RgbaImage background = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    RgbaImage body = RgbaImage::solid(Color(200, 100, 50), 4, 6);
    std::vector<mm8::AppearanceAssetInput> assets = {
        {"art:portrait", portrait}, {"art:bust", bust}, {"art:background", background}, {"art:body", body},
    };
    mm8::AppearanceModelRef rig = {"test:rig", 3};
    mm8::AppearanceImageLayer layer = {{"art:body", std::nullopt}, {2, 3}};
    std::vector<mm8::AppearanceModelDefinition> models = {{rig, {20, 30},
        {{"bare", {layer}}, {"two-handed", {layer}}},
        {{{7, "bare", "armor"}, {layer}, std::nullopt}, {{9, "two-handed", "grip"}, {}, Recti(4, 5, 8, 9)}}}};
    std::vector<mm8::AppearanceModelRequirements> contracts = {{rig, {"two-handed", "bare"},
        {{9, "two-handed", "grip"}, {7, "bare", "armor"}}}};
    std::vector<mm8::AppearanceDefinition> appearances;

    Provider() {
        mm8::AppearanceDefinition definition;
        definition.identity = {4, mm8::AppearanceRef{"test:hero", 2}};
        definition.name = "Independent appearance";
        definition.model = rig;
        definition.portraits.fill({"art:portrait", std::nullopt});
        definition.innBust = {"art:bust", std::nullopt};
        definition.creationBackground = {"art:background", std::nullopt};
        appearances.push_back(definition);
    }

    mm8::AppearanceCatalog catalog() const {
        return {GameTitle::MM8, appearances, models, contracts, assets};
    }
};

} // namespace

UNIT_TEST(MM8AppearanceCatalog, StableReferencesUseSeparateExplicitVersionedDomains) {
    EXPECT_TRUE(mm8::isValidAppearanceRef({"test:hero-v2", 1}));
    EXPECT_TRUE(mm8::isValidAppearanceModelRef({"test:hero-v2", 1}));
    for (const auto &id : {"", "native", "mm8:hero", "bad:name:more", ":missing", "test:", "Test:hero", "test:Hero",
                           "test:../hero", "test:hero/path", "test:hero\n", "test:hero path"}) {
        EXPECT_FALSE(mm8::isValidAppearanceRef({id, 1})) << id;
        EXPECT_FALSE(mm8::isValidAppearanceModelRef({id, 1})) << id;
    }
    EXPECT_FALSE(mm8::isValidAppearanceRef({"test:hero", 0}));
    EXPECT_FALSE(mm8::isValidAppearanceModelRef({"test:rig", 0}));
    EXPECT_FALSE(mm8::isValidAppearanceRef({"test:" + std::string(128, 'a'), 1}));
}

UNIT_TEST(MM8AppearanceCatalog, NativeDispatchIsExplicitAndCannotSubstituteForARequiredCustomProvider) {
    const mm8::AppearanceCatalog native(GameTitle::MM8, {}, {}, {}, {});
    for (int face = 0; face < 30; ++face)
        EXPECT_EQ(native.resolve({face, std::nullopt}), nullptr);
    EXPECT_THROW(native.resolve({-1, std::nullopt}), Exception);
    EXPECT_THROW(native.resolve({30, std::nullopt}), Exception);
    EXPECT_THROW(native.resolve({4, mm8::AppearanceRef{"test:hero", 2}}), Exception);
    EXPECT_THROW((void)mm8::AppearanceCatalog(GameTitle::MM7, {}, {}, {}, {}), Exception);
    EXPECT_THROW((void)mm8::AppearanceCatalog(GameTitle::MM6, {}, {}, {}, {}), Exception);
}

UNIT_TEST(MM8AppearanceCatalog, CatalogOwnsPixelsDefinitionsContractsAndStableOrderingAcrossCopies) {
    auto source = std::make_unique<Provider>();
    const auto first = source->appearances[0].identity;
    auto other = source->appearances[0];
    other.identity = {21, mm8::AppearanceRef{"test:another", 7}}; // Shared model, different native shadow, no class alias.
    source->appearances.push_back(other);
    auto catalog = source->catalog();
    auto retained = catalog;
    EXPECT_EQ(catalog.registeredAppearances(), (std::vector{other.identity, first}));
    EXPECT_EQ(catalog.pixelBytes(), 4u * (59 * 79 + 63 * 73 + 172 * 378 + 4 * 6));
    source->portrait.fill(Color(255, 0, 0));
    source->body.fill(Color());
    source->appearances[0].name = "Changed";
    source->models[0].poses.clear();
    source->contracts[0].poses.clear();
    source.reset();
    catalog = mm8::AppearanceCatalog(GameTitle::MM8, {}, {}, {}, {});
    ASSERT_NE(retained.resolve(first), nullptr);
    EXPECT_EQ(retained.resolve(first)->name, "Independent appearance");
    EXPECT_EQ(retained.image(retained.resolve(first)->portraits[0])[0][0], Color(20, 40, 60));
    EXPECT_EQ(retained.pose({"test:rig", 3}, "bare").layers[0].position, Pointi(2, 3));
    EXPECT_EQ(retained.requirements({"test:rig", 3}).poses, (std::vector<std::string>{"two-handed", "bare"}));
    EXPECT_EQ(retained.image(retained.pose({"test:rig", 3}, "bare").layers[0].art)[0][0], Color(200, 100, 50));
    EXPECT_EQ(retained.fit({"test:rig", 3}, {9, "two-handed", "grip"}).inventoryThumbnail, Recti(4, 5, 8, 9));
}

UNIT_TEST(MM8AppearanceCatalog, RequiredIdentityVersionShadowAndModelDependenciesNeverGuess) {
    Provider source;
    const auto catalog = source.catalog();
    for (int fault = 0; fault < 6; ++fault) {
        auto identity = source.appearances[0].identity;
        if (fault == 0) identity.appearance->id = "test:missing";
        if (fault == 1) identity.appearance->version = 3;
        if (fault == 2) identity.nativeShadow = 5;
        if (fault == 3) identity.appearance->version = 0;
        if (fault == 4) identity.appearance->id = "mm8:hero";
        if (fault == 5) identity.nativeShadow = 30;
        EXPECT_THROW(catalog.resolve(identity), Exception);
    }
    EXPECT_THROW(catalog.model({"test:rig", 4}), Exception);
    EXPECT_THROW(catalog.model({"test:missing", 3}), Exception);
    EXPECT_THROW(catalog.pose(source.rig, "missing"), Exception);
    EXPECT_THROW(catalog.fit(source.rig, {8, "bare", "armor"}), Exception);
    source.appearances[0].model.version = 4;
    EXPECT_THROW((void)source.catalog(), Exception);
    EXPECT_EQ(catalog.resolve({4, mm8::AppearanceRef{"test:hero", 2}})->model.version, 3u);
}

UNIT_TEST(MM8AppearanceCatalog, EveryNativePortraitSlotAndSurfaceNeedsACompleteVisibleBinding) {
    for (int frame = 0; frame < 56; ++frame) {
        Provider source;
        source.appearances[0].portraits[frame].image = "art:missing";
        EXPECT_THROW((void)source.catalog(), Exception) << frame;
        source.appearances[0].portraits[frame].fallback = "art:portrait";
        const auto catalog = source.catalog();
        EXPECT_TRUE(catalog.usesFallback(source.appearances[0].portraits[frame]));
        EXPECT_FALSE(catalog.usesFallback(source.appearances[0].portraits[(frame + 1) % 56]));
    }
    for (int fault = 0; fault < 7; ++fault) {
        Provider source;
        if (fault == 0) source.appearances[0].portraits[55] = {"art:body", "art:portrait"}; // Present bad size cannot fall back.
        if (fault == 1) source.appearances[0].innBust.image = "art:missing";
        if (fault == 2) source.appearances[0].creationBackground.image = "art:missing";
        if (fault == 3) source.appearances[0].innBust.image = "art:portrait";
        if (fault == 4) source.appearances[0].creationBackground.image = "art:bust";
        if (fault == 5) source.appearances[0].portraits[0].fallback = "art:missing";
        if (fault == 6) source.appearances[0].portraits[0].image = "../outside.png";
        EXPECT_THROW((void)source.catalog(), Exception) << fault;
    }
}

UNIT_TEST(MM8AppearanceCatalog, PoseContractsAreIndependentCompleteVersionedAndUnambiguous) {
    const std::vector<std::function<void(Provider &)>> faults = {
        [](Provider &p) { p.contracts.clear(); },
        [](Provider &p) { p.contracts[0].model.version++; },
        [](Provider &p) { p.contracts[0].poses[0] = "bare"; },
        [](Provider &p) { p.contracts[0].poses[0] = "unknown"; },
        [](Provider &p) { p.models[0].poses.pop_back(); },
        [](Provider &p) { p.models[0].poses[0].key = "unknown"; },
        [](Provider &p) { p.models[0].poses[0].key = "two-handed"; },
        [](Provider &p) { p.models[0].poses[0].layers.clear(); },
        [](Provider &p) { p.models[0].canvas = {0, 30}; },
        [](Provider &p) { p.models[0].canvas = {513, 30}; },
        [](Provider &p) { p.contracts[0].poses[0] = "bad/pose"; },
    };
    for (size_t index = 0; index < faults.size(); ++index) {
        Provider source;
        faults[index](source);
        EXPECT_THROW((void)source.catalog(), Exception) << index;
    }
}

UNIT_TEST(MM8AppearanceCatalog, EquipmentRequiresEveryExactFitOrAnExplicitBoundedThumbnail) {
    const std::vector<std::function<void(Provider &)>> faults = {
        [](Provider &p) { p.models[0].equipment.pop_back(); },
        [](Provider &p) { p.models[0].equipment[0].key.nativeItem = 8; },
        [](Provider &p) { p.models[0].equipment[0].key.pose = "unknown"; },
        [](Provider &p) { p.models[0].equipment[0].key.part = "grip"; },
        [](Provider &p) { p.models[0].equipment[0].key = p.models[0].equipment[1].key; },
        [](Provider &p) { p.models[0].equipment[0].layers.clear(); },
        [](Provider &p) { p.models[0].equipment[1].inventoryThumbnail.reset(); },
        [](Provider &p) { p.models[0].equipment[1].layers.push_back(p.layer); },
        [](Provider &p) { p.models[0].equipment[1].inventoryThumbnail = Recti(-1, 0, 5, 5); },
        [](Provider &p) { p.models[0].equipment[1].inventoryThumbnail = Recti(1, 2, 20, 30); },
        [](Provider &p) { p.models[0].equipment[1].inventoryThumbnail = Recti(0, 0, 0, 5); },
        [](Provider &p) { p.contracts[0].equipment[0] = p.contracts[0].equipment[1]; },
        [](Provider &p) { p.contracts[0].equipment[0].nativeItem = 0; },
    };
    for (size_t index = 0; index < faults.size(); ++index) {
        Provider source;
        faults[index](source);
        EXPECT_THROW((void)source.catalog(), Exception) << index;
    }
    Provider source;
    source.models[0].equipment[1].inventoryThumbnail = Recti(0, 0, 20, 30);
    EXPECT_NO_THROW((void)source.catalog()); // Exactly touches the full canvas boundary.
}

UNIT_TEST(MM8AppearanceCatalog, ClippingAndAlphaCannotHideEveryPixelOfARequiredPoseOrFit) {
    Provider source;
    source.body.fill(Color());
    source.body[0][0] = Color(0, 0, 0, 1); // Any positive alpha remains meaningful for drawing/hits.
    auto &layers = source.models[0].poses[0].layers;
    layers[0].position = {19, 29};
    EXPECT_NO_THROW((void)source.catalog());
    layers[0].position = {-1, 0}; // The only foreground pixel is clipped away.
    EXPECT_THROW((void)source.catalog(), Exception);
    layers[0].position = {20, 29};
    EXPECT_THROW((void)source.catalog(), Exception);
    layers[0].position = {-513, 0};
    EXPECT_THROW((void)source.catalog(), Exception);
    layers[0].position = {0, 0};
    source.body.fill(Color());
    EXPECT_THROW((void)source.catalog(), Exception); // Present transparent art is invalid, including with a fallback.
}

UNIT_TEST(MM8AppearanceCatalog, DuplicateProviderAndAssetIdsRefuseEvenAcrossDifferentVersions) {
    for (int fault = 0; fault < 5; ++fault) {
        Provider source;
        if (fault == 0) source.appearances.push_back(source.appearances[0]);
        if (fault == 1) {
            auto copy = source.appearances[0];
            copy.identity.appearance->version++;
            source.appearances.push_back(copy);
        }
        if (fault == 2) {
            auto model = source.models[0];
            model.identity.version++;
            source.models.push_back(model);
            auto contract = source.contracts[0];
            contract.model.version++;
            source.contracts.push_back(contract);
        }
        if (fault == 3) source.assets.push_back(source.assets[0]);
        if (fault == 4) source.appearances[0].name = "Hidden\fcontrol";
        EXPECT_THROW((void)source.catalog(), Exception) << fault;
    }
    Provider source;
    source.appearances[0].identity.appearance->id = source.rig.id;
    EXPECT_NO_THROW((void)source.catalog()); // Model and appearance IDs inhabit different domains.
}

UNIT_TEST(MM8AppearanceCatalog, MalformedDecodedImagesAndExplicitFallbacksRefuseBeforePublication) {
    for (int fault = 0; fault < 6; ++fault) {
        Provider source;
        RgbaImage large;
        if (fault == 0) source.assets[0].pixels = RgbaImageView();
        if (fault == 1) source.assets[0].id = "art:bad/path";
        if (fault == 2) source.assets[0].pixels = RgbaImageView(nullptr, 59, 79);
        if (fault == 3) {
            large = RgbaImage::solid(Color(1, 2, 3), 513, 1);
            source.assets[0].pixels = large;
        }
        if (fault == 4) source.appearances[0].portraits[0].fallback = "../fallback";
        if (fault == 5) source.models[0].poses[0].layers.resize(33, source.layer);
        EXPECT_THROW((void)source.catalog(), Exception) << fault;
    }
    Provider source;
    const auto catalog = source.catalog();
    EXPECT_THROW(catalog.image({"art:missing", std::nullopt}), Exception);
    EXPECT_THROW(catalog.usesFallback({"art:missing", "art:also-missing"}), Exception);
}

UNIT_TEST(MM8AppearanceCatalog, PixelBudgetAndDefinitionBoundsApplyBeforeUnboundedCopying) {
    RgbaImage image = RgbaImage::solid(Color(1, 2, 3), 512, 512);
    std::vector<mm8::AppearanceAssetInput> assets;
    for (int i = 0; i < 64; ++i)
        assets.push_back({"art:tile-" + std::to_string(i), image});
    {
        const mm8::AppearanceCatalog catalog(GameTitle::MM8, {}, {}, {}, assets);
        EXPECT_EQ(catalog.pixelBytes(), 64u * 1024 * 1024);
    }
    assets.push_back({"art:over-budget", image});
    EXPECT_THROW((void)mm8::AppearanceCatalog(GameTitle::MM8, {}, {}, {}, assets), Exception);
    std::vector<mm8::AppearanceDefinition> tooMany(257);
    EXPECT_THROW((void)mm8::AppearanceCatalog(GameTitle::MM8, tooMany, {}, {}, {}), Exception);
    assets.resize(4097);
    EXPECT_THROW((void)mm8::AppearanceCatalog(GameTitle::MM8, {}, {}, {}, assets), Exception);
}

UNIT_TEST(MM8AppearanceCatalog, SharedAssetsCannotHideAnUnboundedLayerRecipe) {
    Provider source;
    source.models[0].poses.resize(1);
    source.models[0].equipment.clear();
    source.contracts[0].poses = {"bare"};
    source.contracts[0].equipment.clear();
    for (int item = 1; item <= 2050; ++item) {
        const mm8::AppearanceFitKey key{item, "bare", "armor"};
        source.models[0].equipment.push_back({key, std::vector(32, source.layer), std::nullopt});
        source.contracts[0].equipment.push_back(key);
    }
    EXPECT_THROW((void)source.catalog(), Exception);
}

UNIT_TEST(MM8AppearanceCatalog, OnlySelectedOmittedSublayersMayBeExplicitlyHidden) {
    Provider source;
    const mm8::AppearanceFitKey alternate{7, "two-handed", "armor"};
    source.models[0].equipment.push_back({alternate, {source.layer}, std::nullopt});
    source.contracts[0].equipment.push_back(alternate);
    auto &fit = source.models[0].equipment[0];
    fit.layers.clear();
    fit.hidden = true;
    EXPECT_THROW((void)source.catalog(), Exception);
    source.contracts[0].mayHide.push_back(fit.key);
    const auto catalog = source.catalog();
    EXPECT_TRUE(catalog.fit(source.rig, fit.key).hidden);
    EXPECT_EQ(catalog.requirements(source.rig).mayHide, (std::vector{fit.key}));
    fit.layers.push_back(source.layer);
    EXPECT_THROW((void)source.catalog(), Exception);
    fit.layers.clear();
    fit.inventoryThumbnail = Recti(0, 0, 5, 5);
    EXPECT_THROW((void)source.catalog(), Exception);
    fit.inventoryThumbnail.reset();
    source.contracts[0].mayHide.push_back(fit.key);
    EXPECT_THROW((void)source.catalog(), Exception);
    source.contracts[0].mayHide = {{8, "bare", "armor"}};
    EXPECT_THROW((void)source.catalog(), Exception);
    source.contracts[0].mayHide = {fit.key, alternate};
    EXPECT_THROW((void)source.catalog(), Exception); // A selected contract cannot waive all visible fits for an item.
}
