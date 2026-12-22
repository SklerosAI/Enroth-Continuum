#include <array>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8AppearanceManifest.h"

#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Proxy/ProxyFileSystem.h"
#include "Library/Image/Png.h"
#include "Library/Json/Json.h"

#include "Utility/Exception.h"

namespace {

struct Pack {
    MemoryFileSystem files{"appearance-pack"};
    Json source;
    mm8::AppearanceModelRef model{"test:rig", 3};
    mm8::AppearanceIdentity identity{4, mm8::AppearanceRef{"test:hero", 2}};
    mm8::AppearanceRequirementsProvider requirements = [](const auto &ref, int face) {
        if (face != 20)
            throw Exception("Test requires template20 independently of shadow4");
        return mm8::AppearanceModelRequirements{ref, {"bare", "holding"}, {{7, "holding", "main"}, {7, "holding", "sleeve"}},
            {{7, "holding", "sleeve"}}};
    };

    Pack() {
        const Json art = {{"image", "art:body"}};
        const Json layer = {{"art", art}, {"position", {2, 3}}, {"rectangularHit", true}};
        source = {{"version", 1}, {"game", "mm8"}, {"assets", Json::array()},
            {"models", Json::array({{{"id", model.id}, {"version", model.version}, {"nativeTemplate", 20}, {"canvas", {20, 30}},
                {"poses", {{{"key", "bare"}, {"layers", {layer}}}, {{"key", "holding"}, {"layers", {layer}}}}},
                {"equipment", {{{"item", 7}, {"pose", "holding"}, {"part", "main"}, {"inventoryThumbnail", {4, 5, 8, 9}}},
                               {{"item", 7}, {"pose", "holding"}, {"part", "sleeve"}, {"hidden", true}}}}}})},
            {"appearances", Json::array({{{"id", "test:hero"}, {"version", 2}, {"nativeShadow", 4}, {"name", "Independent art"},
                {"model", {{"id", model.id}, {"version", model.version}}},
                {"portraits", std::vector<Json>(56, {{"image", "art:portrait"}})},
                {"innBust", {{"image", "art:bust"}}}, {"creationBackground", {{"image", "art:background"}}}}})}};
        add("portrait", {59, 79});
        add("bust", {63, 73});
        add("background", {172, 378});
        add("body", {4, 6});
    }

    void add(std::string name, Sizei size) {
        source["assets"].push_back({{"id", "art:" + name}, {"path", name + ".png"}});
        files.write("mods/mm8/appearances/" + name + ".png", png::encode(RgbaImage::solid(Color(20, 40, 60), size)));
    }

    mm8::AppearanceCatalog parse() const {
        return mm8::parseAppearanceCatalog(Blob::fromString(source.dump()), files, GameTitle::MM8, requirements);
    }
};

class ObservedFiles : public ProxyFileSystem {
 public:
    explicit ObservedFiles(FileSystem *base) : ProxyFileSystem(base) {}
    mutable std::vector<std::string> opened;
    mutable int stats = 0;
    std::string lieAboutSize;
    bool forbidIO = false;

 private:
    FileStat _stat(FileSystemPathView path) const override {
        ++stats;
        if (forbidIO)
            throw Exception("Unexpected stat");
        auto result = ProxyFileSystem::_stat(path);
        if (path.string() == lieAboutSize)
            result.size = 1;
        return result;
    }
    Blob _read(FileSystemPathView) const override {
        throw Exception("Unbounded whole-file read is forbidden");
    }
    std::unique_ptr<InputStream> _openForReading(FileSystemPathView path) const override {
        if (forbidIO)
            throw Exception("Unexpected open");
        opened.emplace_back(path.string());
        return ProxyFileSystem::_openForReading(path);
    }
};

} // namespace

UNIT_TEST(MM8AppearanceManifest, FileLoaderCopiesPixelsAndSelectedContractsIndependentlyOfShadowAndFileLifetime) {
    Pack pack;
    pack.files.write(mm8::appearanceManifestPath, Blob::fromString(pack.source.dump()));
    ObservedFiles observed(&pack.files);
    auto catalog = mm8::loadAppearanceCatalog(observed, GameTitle::MM8, pack.requirements);
    EXPECT_EQ(observed.opened.size(), 5u); // Manifest plus four bounded PNG streams. Never FileSystem::read.
    pack.files.clear();
    pack.source.clear();
    auto retained = catalog;
    catalog = mm8::AppearanceCatalog(GameTitle::MM8, {}, {}, {}, {});
    const auto *appearance = retained.resolve(pack.identity);
    ASSERT_NE(appearance, nullptr);
    EXPECT_EQ(retained.image(appearance->portraits[55])[0][0], Color(20, 40, 60));
    EXPECT_EQ(retained.pose(pack.model, "bare").layers[0].position, Pointi(2, 3));
    EXPECT_TRUE(retained.pose(pack.model, "bare").layers[0].rectangularHit);
    EXPECT_EQ(retained.fit(pack.model, {7, "holding", "main"}).inventoryThumbnail, Recti(4, 5, 8, 9));
    EXPECT_TRUE(retained.fit(pack.model, {7, "holding", "sleeve"}).hidden);
}

UNIT_TEST(MM8AppearanceManifest, NativeOnlyWhenManifestMissingAndWrongTitleRefusesBeforeFilesystemIO) {
    MemoryFileSystem files("empty");
    EXPECT_TRUE(mm8::loadAppearanceCatalog(files, GameTitle::MM8, {}).registeredAppearances().empty());
    ObservedFiles observed(&files);
    observed.forbidIO = true;
    EXPECT_THROW(mm8::loadAppearanceCatalog(observed, GameTitle::MM7, {}), Exception);
    EXPECT_THROW(mm8::parseAppearanceCatalog(Blob(), observed, GameTitle::MM6, {}), Exception);
    EXPECT_EQ(observed.stats, 0);
    EXPECT_TRUE(observed.opened.empty());
    files.write(mm8::appearanceManifestPath, Blob::fromString("broken"));
    EXPECT_THROW(mm8::loadAppearanceCatalog(files, GameTitle::MM8, {}), Exception);
    files.clear();
    files.write("mods/mm8/appearances.json/child", Blob::fromString("directory"));
    EXPECT_THROW(mm8::loadAppearanceCatalog(files, GameTitle::MM8, {}), Exception);
}

UNIT_TEST(MM8AppearanceManifest, MissingImageRequiresExplicitOptionalAndUsableDeclaredFallback) {
    Pack pack;
    EXPECT_TRUE(pack.files.remove("mods/mm8/appearances/body.png"));
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["assets"][3]["optional"] = true;
    EXPECT_THROW(pack.parse(), Exception);
    for (auto &pose : pack.source["models"][0]["poses"])
        pose["layers"][0]["art"]["fallback"] = "art:portrait";
    const auto catalog = pack.parse();
    const auto &binding = catalog.pose(pack.model, "bare").layers[0].art;
    EXPECT_TRUE(catalog.usesFallback(binding));
    EXPECT_EQ(catalog.image(binding).size(), Sizei(59, 79));
    pack.files.write("mods/mm8/appearances/body.png", Blob::fromString("present but malformed"));
    EXPECT_THROW(pack.parse(), Exception); // A broken present primary never silently falls back.
}

UNIT_TEST(MM8AppearanceManifest, FallbackAssetMustBeDeclaredPresentAndFitItsRole) {
    Pack pack;
    pack.source["appearances"][0]["portraits"][0]["fallback"] = "art:undeclared";
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["appearances"][0]["portraits"][0]["fallback"] = "art:body";
    EXPECT_TRUE(pack.files.remove("mods/mm8/appearances/portrait.png"));
    pack.source["assets"][0]["optional"] = true;
    EXPECT_THROW(pack.parse(), Exception); // The fallback for a portrait must also be 59x79.
    pack.source["assets"][3]["optional"] = true;
    EXPECT_TRUE(pack.files.remove("mods/mm8/appearances/body.png"));
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, CanonicalRelativePngPathsAreSeparateFromAssetIds) {
    Pack pack;
    for (const auto &path : {"/body.png", "../body.png", "a/../../body.png", "./body.png", "a//body.png", "a/./body.png",
                            "a/../body.png", "a\\body.png", "file:body.png", "body.jpg", "body.png/", "a/%2e/body.png"}) {
        pack.source["assets"][3]["path"] = path;
        EXPECT_THROW(pack.parse(), Exception) << path;
    }
    pack.source["assets"][3]["path"] = "nested/Body-1.png";
    pack.files.write("mods/mm8/appearances/nested/Body-1.png", png::encode(RgbaImage::solid(Color(10, 20, 30), 4, 6)));
    EXPECT_NO_THROW(pack.parse());
    pack.source["assets"][3]["id"] = "art:body/path";
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, StrictSchemaRejectsUnknownKeysAtEveryObjectLevelAndMissingRequiredProperties) {
    for (const auto &pointer : {"", "/assets/0", "/models/0", "/models/0/poses/0", "/models/0/poses/0/layers/0",
                               "/models/0/poses/0/layers/0/art", "/models/0/equipment/0", "/appearances/0", "/appearances/0/model",
                               "/appearances/0/portraits/0", "/appearances/0/innBust", "/appearances/0/creationBackground"}) {
        Pack pack;
        pack.source[Json::json_pointer(pointer)]["typo"] = true;
        EXPECT_THROW(pack.parse(), Exception) << pointer;
    }
    for (const auto &property : {"version", "game", "assets", "models", "appearances"}) {
        Pack pack;
        pack.source.erase(property);
        EXPECT_THROW(pack.parse(), Exception) << property;
    }
}

UNIT_TEST(MM8AppearanceManifest, DuplicateJsonKeysDepthAndManifestByteLimitsRefuse) {
    Pack pack;
    std::string rootDuplicate = pack.source.dump();
    rootDuplicate.insert(1, R"("version":1,)");
    std::string nestedDuplicate = pack.source.dump();
    const std::string needle = R"("id":"test:rig")";
    nestedDuplicate.replace(nestedDuplicate.find(needle), needle.size(), R"("id":"test:rig","\u0069d":"test:rig")");
    for (const auto &input : {rootDuplicate, nestedDuplicate})
        EXPECT_THAT([&] { (void)mm8::parseAppearanceCatalog(Blob::fromString(input), pack.files, GameTitle::MM8, pack.requirements); },
            testing::ThrowsMessage<Exception>(testing::HasSubstr("repeats a JSON property")));
    EXPECT_THAT([&] {
        (void)mm8::parseAppearanceCatalog(Blob::fromString(std::string(33, '[') + "0" + std::string(33, ']')),
            pack.files, GameTitle::MM8, pack.requirements);
    }, testing::ThrowsMessage<Exception>(testing::HasSubstr("bounded nesting depth")));
    EXPECT_THAT([&] {
        (void)mm8::parseAppearanceCatalog(Blob::fromString(std::string(1024 * 1024 + 1, ' ')),
            pack.files, GameTitle::MM8, pack.requirements);
    }, testing::ThrowsMessage<Exception>(testing::HasSubstr("1 MiB byte budget")));
}

UNIT_TEST(MM8AppearanceManifest, ExactTypesAndVersionsDoNotCoerceFloatsBooleansOrOverflowingIntegers) {
    for (const auto &pointer : {"/version", "/models/0/version", "/models/0/nativeTemplate", "/models/0/canvas/0",
                               "/models/0/equipment/0/item", "/appearances/0/nativeShadow"}) {
        for (const Json bad : {Json(true), Json(1.0), Json("1"), Json(UINT64_MAX), Json(-1)}) {
            Pack pack;
            pack.source[Json::json_pointer(pointer)] = bad;
            EXPECT_THROW(pack.parse(), Exception) << pointer << " " << bad;
        }
    }
    for (const auto &pointer : {"/assets/0/optional", "/models/0/poses/0/layers/0/rectangularHit", "/models/0/equipment/1/hidden"}) {
        Pack pack;
        pack.source[Json::json_pointer(pointer)] = 1;
        EXPECT_THROW(pack.parse(), Exception) << pointer;
    }
    Pack pack;
    pack.source["models"][0]["version"] = 0;
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["models"][0]["version"] = 3;
    pack.source["game"] = "mm7";
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, ExactSelectedContractsAndSingleFitPoliciesCannotBeReplacedByAuthorClaims) {
    Pack pack;
    const auto retained = pack.parse();
    pack.source["models"][0]["equipment"][0]["layers"] = pack.source["models"][0]["poses"][0]["layers"];
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["models"][0]["equipment"][0].erase("layers");
    pack.source["models"][0]["equipment"][1]["part"] = "main";
    EXPECT_THROW(pack.parse(), Exception); // Author cannot hide the mandatory visible item part.
    pack.source["models"][0]["equipment"].clear();
    EXPECT_THROW(pack.parse(), Exception); // Author cannot shrink the selected fitting domain.
    EXPECT_EQ(retained.resolve(pack.identity)->name, "Independent art");
    EXPECT_EQ(retained.model(pack.model).equipment.size(), 2u); // Failed candidate never replaces an existing provider.
}

UNIT_TEST(MM8AppearanceManifest, MissingWrongOrMismatchedModelProvidersAndRepeatedIdentitiesRefuse) {
    Pack pack;
    auto provider = pack.requirements;
    pack.requirements = {};
    EXPECT_THROW(pack.parse(), Exception);
    pack.requirements = [provider](const auto &ref, int face) {
        auto result = provider(ref, face);
        ++result.model.version;
        return result;
    };
    EXPECT_THROW(pack.parse(), Exception);
    pack.requirements = provider;
    pack.source["appearances"][0]["model"]["version"] = 4;
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["appearances"][0]["model"]["version"] = 3;
    pack.source["assets"].push_back(pack.source["assets"][0]);
    EXPECT_THROW(pack.parse(), Exception);
    pack.source["assets"].erase(4);
    pack.source["models"].push_back(pack.source["models"][0]);
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, PngGeometryAlphaAndIndividualEncodedBudgetsRefuseMalformedPresentArt) {
    Pack pack;
    for (Sizei size : {Sizei(513, 1), Sizei(1, 513)}) {
        pack.files.write("mods/mm8/appearances/body.png", png::encode(RgbaImage::solid(Color(1, 2, 3), size)));
        EXPECT_THAT([&] { (void)pack.parse(); },
            testing::ThrowsMessage<Exception>(testing::HasSubstr("PNG dimensions exceed 512 x 512")));
    }
    pack.files.write("mods/mm8/appearances/body.png", png::encode(RgbaImage::solid(Color(), 4, 6)));
    EXPECT_THROW(pack.parse(), Exception);
    pack.files.write("mods/mm8/appearances/body.png", Blob::fromString(std::string(4 * 1024 * 1024 + 1, 'x')));
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, BoundedStreamsRefuseGrowthAfterStatForManifestAndImages) {
    Pack pack;
    ObservedFiles observed(&pack.files);
    pack.files.write(mm8::appearanceManifestPath, Blob::fromString(std::string(1024 * 1024 + 1, ' ')));
    observed.lieAboutSize = std::string(mm8::appearanceManifestPath);
    EXPECT_THAT([&] { (void)mm8::loadAppearanceCatalog(observed, GameTitle::MM8, pack.requirements); },
        testing::ThrowsMessage<Exception>(testing::HasSubstr("grew beyond its byte budget")));
    EXPECT_EQ(observed.opened, (std::vector<std::string>{std::string(mm8::appearanceManifestPath)}));
    pack.files.write("mods/mm8/appearances/body.png", Blob::fromString(std::string(4 * 1024 * 1024 + 1, 'x')));
    observed.lieAboutSize = "mods/mm8/appearances/body.png";
    EXPECT_THAT([&] {
        (void)mm8::parseAppearanceCatalog(Blob::fromString(pack.source.dump()), observed, GameTitle::MM8, pack.requirements);
    }, testing::ThrowsMessage<Exception>(testing::HasSubstr("grew beyond its byte budget")));
}

UNIT_TEST(MM8AppearanceManifest, AggregateDecodedPixelBudgetIsEnforcedBeforeNextPngAllocation) {
    Pack pack;
    pack.source["assets"].clear();
    pack.source["models"].clear();
    pack.source["appearances"].clear();
    const Blob encoded = png::encode(RgbaImage::solid(Color(10, 20, 30), 512, 512));
    for (int i = 0; i < 64; ++i) {
        const std::string name = "large" + std::to_string(i);
        pack.source["assets"].push_back({{"id", "art:" + name}, {"path", name + ".png"}});
        pack.files.write("mods/mm8/appearances/" + name + ".png", encoded);
    }
    EXPECT_EQ(pack.parse().pixelBytes(), 64u * 1024 * 1024);
    pack.source["assets"].push_back({{"id", "art:extra"}, {"path", "large0.png"}});
    EXPECT_THAT([&] { (void)pack.parse(); },
        testing::ThrowsMessage<Exception>(testing::HasSubstr("decoded pixels exceed the 64 MiB budget")));
}

UNIT_TEST(MM8AppearanceManifest, AggregateEncodedImageBudgetIncludesEveryDeclaredPresentAsset) {
    Pack pack;
    pack.source["assets"].clear();
    pack.source["models"].clear();
    pack.source["appearances"].clear();
    std::string bytes(png::encode(RgbaImage::solid(Color(10, 20, 30), 1, 1)).str());
    bytes.resize(4 * 1024 * 1024, '\0'); // Valid PNG with irrelevant trailing bytes still consumes the encoded budget.
    const Blob encoded = Blob::fromString(std::move(bytes));
    for (int i = 0; i < 16; ++i) {
        const std::string name = "large" + std::to_string(i);
        pack.source["assets"].push_back({{"id", "art:" + name}, {"path", name + ".png"}});
        pack.files.write("mods/mm8/appearances/" + name + ".png", encoded);
    }
    EXPECT_EQ(pack.parse().pixelBytes(), 16u * sizeof(Color));
    pack.source["assets"].push_back({{"id", "art:extra"}, {"path", "large0.png"}});
    EXPECT_THROW(pack.parse(), Exception);
}

UNIT_TEST(MM8AppearanceManifest, CompatibleVersionsAreDistinctAndEarlierForAppearancesAndModels) {
    // Appearances and models list earlier versions whose saved selections load as the current version.
    Pack pack;
    pack.source["models"][0]["compatibleVersions"] = {1, 2};
    pack.source["appearances"][0]["compatibleVersions"] = {1};
    const auto catalog = pack.parse();
    const auto *appearance = catalog.findAppearance("test:hero");
    const auto *model = catalog.findModel("test:rig");
    ASSERT_NE(appearance, nullptr);
    ASSERT_NE(model, nullptr);
    EXPECT_TRUE(mm8::acceptsSavedAppearanceVersion(*appearance, 1));
    EXPECT_TRUE(mm8::acceptsSavedAppearanceVersion(*appearance, 2));
    EXPECT_FALSE(mm8::acceptsSavedAppearanceVersion(*appearance, 3));
    for (uint32_t version : {1u, 2u, 3u})
        EXPECT_TRUE(mm8::acceptsSavedAppearanceVersion(*model, version));
    EXPECT_FALSE(mm8::acceptsSavedAppearanceVersion(*model, 4));
    EXPECT_EQ(catalog.findAppearance("test:rig"), nullptr);
    EXPECT_EQ(catalog.findModel("test:hero"), nullptr);
    for (const char *owner : {"models", "appearances"}) {
        for (const Json &bad : {Json(1), Json::array({3}), Json::array({0}), Json::array({1, 1}), Json::array({true})}) {
            Pack broken;
            broken.source[owner][0]["compatibleVersions"] = bad;
            EXPECT_THROW(broken.parse(), Exception) << owner << " " << bad.dump();
        }
    }
}
