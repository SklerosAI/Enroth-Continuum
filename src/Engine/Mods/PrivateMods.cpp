#include "Engine/Mods/PrivateMods.h"

#include <array>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Library/Image/Png.h"
#include "Library/Logger/Logger.h"
#include "Utility/Memory/Blob.h"
#include "Utility/System/Fs.h"

#include "Utility/AcceptanceRed.h"

namespace mm7::mods {
namespace {

constexpr std::array<std::string_view, static_cast<size_t>(PortraitMood::Count)> moodNames = {
    "normal", "talk", "smile", "sad", "hurt", "pain", "afraid", "cast", "sleep", "unconscious",
    "weak", "cursed", "drunk", "insane", "sick", "paralyzed", "stone", "zombie", "dead", "eradicated"
};

class PortraitLoader final : public ImageLoader {
 public:
    PortraitLoader(std::string name, RgbaImage image)
        : ImageLoader(nullptr, name), image(std::move(image)), imageSize(this->image.size()) {}

    RgbaImage loadRgba() override { return std::move(image); }
    Sizei loadSize() override { return imageSize; }

 private:
    RgbaImage image;
    Sizei imageSize;
};

std::unique_ptr<GraphicsImage> readPrivateImage(PathView path, std::string name) {
    if (!fs::exists(path))
        return nullptr;
    try {
        Blob data = Blob::fromFile(path);
        if (data.size() > 4 * 1024 * 1024)
            throw std::runtime_error("portrait exceeds size limit");
        Sizei size = png::decodeSize(data);
        if (size.w < 32 || size.h < 32 || size.w > 512 || size.h > 512)
            throw std::runtime_error("portrait exceeds dimension limit");
        RgbaImage image = png::decode(data);
        return GraphicsImage::Create(std::make_unique<PortraitLoader>(std::move(name), std::move(image)));
    } catch (const std::exception &) {
        // File paths and decoder errors may reveal private local data.
        MM_WARNING("Ignoring invalid private MM7 image.");
        return nullptr;
    }
}

}  // namespace

bool allArtifactsStorageEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM7 && flag && std::string_view(flag) == "1";
}

bool allArtifactsStorageEnabled(GameTitle title) {
    return allArtifactsStorageEnabled(title, std::getenv("ENROTH_MM7_ALL_ARTIFACTS_STORAGE"));
}

bool chestRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM7 && flag && std::string_view(flag) == "1";
}

bool chestRerollEnabled(GameTitle title) {
    return chestRerollEnabled(title, std::getenv("ENROTH_MM7_CHEST_REROLL")) || monsterLootRerollEnabled(title);
}

bool monsterLootRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM7 && flag && std::string_view(flag) == "1";
}

bool monsterLootRerollEnabled(GameTitle title) {
    return monsterLootRerollEnabled(title, std::getenv("ENROTH_MM7_MONSTER_LOOT_REROLL"));
}

bool dragoonClassEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM7 && flag && std::string_view(flag) == "1";
}

bool dragoonClassEnabled(GameTitle title) {
    return dragoonClassEnabled(title, std::getenv("ENROTH_MM7_DRAGOON_CLASS"));
}

bool vendorRefreshEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM7 && flag && std::string_view(flag) == "1";
}

bool vendorRefreshEnabled(GameTitle title) {
    return vendorRefreshEnabled(title, std::getenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY"));
}

std::unique_ptr<GraphicsImage> loadDragoonClassIcon(PathView directory) {
    return readPrivateImage(directory / "dragoon-class-icon.png", "mm7-mod-dragoon-class-icon");
}

namespace {
bool monsterLootNewGameDragonPending = false;
}

void armMonsterLootNewGameDragon(GameTitle title) {
    monsterLootNewGameDragonPending = monsterLootRerollEnabled(title);
}

void cancelMonsterLootNewGameDragon() {
    monsterLootNewGameDragonPending = false;
}

bool consumeMonsterLootNewGameDragon() {
    return std::exchange(monsterLootNewGameDragonPending, false);
}

PrivatePortraits::~PrivatePortraits() = default;

std::string_view portraitMoodName(PortraitMood mood) {
    size_t index = static_cast<size_t>(mood);
    return index < moodNames.size() ? moodNames[index] : "normal";
}

PortraitMood portraitMood(PortraitId portrait, Condition condition) {
    // A zombie uses PORTRAIT_NORMAL in the original frame table, so its condition takes priority.
    if (condition == CONDITION_ERADICATED || portrait == PORTRAIT_ERADICATED)
        return PortraitMood::Eradicated;
    if (condition == CONDITION_DEAD || portrait == PORTRAIT_DEAD)
        return PortraitMood::Dead;
    if (condition == CONDITION_ZOMBIE)
        return PortraitMood::Zombie;

    switch (portrait) {
    case PORTRAIT_MOUTH_OPEN_WIDE:
    case PORTRAIT_MOUTH_OPEN_A:
    case PORTRAIT_MOUTH_OPEN_O:
        return PortraitMood::Talk;
    case PORTRAIT_SMILE:
    case PORTRAIT_WIDE_SMILE:
        return PortraitMood::Smile;
    case PORTRAIT_SAD:
        return PortraitMood::Sad;
    case PORTRAIT_AVOID_DAMAGE:
    case PORTRAIT_DMGRECVD_MINOR:
        return PortraitMood::Hurt;
    case PORTRAIT_DMGRECVD_MODERATE:
    case PORTRAIT_DMGRECVD_MAJOR:
        return PortraitMood::Pain;
    case PORTRAIT_FEAR:
    case PORTRAIT_SCARED:
        return PortraitMood::Afraid;
    case PORTRAIT_CAST_SPELL:
        return PortraitMood::Cast;
    case PORTRAIT_SLEEP:
        return PortraitMood::Sleep;
    case PORTRAIT_UNCONSCIOUS:
        return PortraitMood::Unconscious;
    case PORTRAIT_WEAK:
        return PortraitMood::Weak;
    case PORTRAIT_CURSED:
        return PortraitMood::Cursed;
    case PORTRAIT_DRUNK:
        return PortraitMood::Drunk;
    case PORTRAIT_INSANE:
        return PortraitMood::Insane;
    case PORTRAIT_POISONED:
    case PORTRAIT_DISEASED:
        return PortraitMood::Sick;
    case PORTRAIT_PARALYZED:
        return PortraitMood::Paralyzed;
    case PORTRAIT_PETRIFIED:
        return PortraitMood::Stone;
    default:
        return PortraitMood::Normal;
    }
}

void PrivatePortraits::load(PathView directory) {
    Path root = directory / "portraits";
    for (int slot = 1; slot <= 4; ++slot) {
        auto &images = portraits[slot - 1];
        Path slotRoot = root / std::to_string(slot);
        images[static_cast<size_t>(PortraitMood::Normal)] =
            readPrivateImage(slotRoot / "normal.png", "mm7-mod-portrait-" + std::to_string(slot) + "-normal");
        if (!images[static_cast<size_t>(PortraitMood::Normal)])
            images[static_cast<size_t>(PortraitMood::Normal)] =
                readPrivateImage(directory / ("portrait-" + std::to_string(slot) + ".png"),
                                 "mm7-mod-portrait-" + std::to_string(slot) + "-normal");
        if (!images[static_cast<size_t>(PortraitMood::Normal)])
            continue;
        MM_INFO("Loaded private MM7 portrait override for party slot {}.", slot);
        for (size_t mood = 1; mood < moodNames.size(); ++mood) {
            images[mood] = readPrivateImage(slotRoot / (std::string(moodNames[mood]) + ".png"),
                                             "mm7-mod-portrait-" + std::to_string(slot) + "-" + std::string(moodNames[mood]));
        }
    }
}

GraphicsImage *PrivatePortraits::get(int partySlot, PortraitId portrait, Condition condition) const {
    if (partySlot < 0 || partySlot >= portraits.size())
        return nullptr;
    const auto &images = portraits[partySlot];
    PortraitMood mood = portraitMood(portrait, condition);
    GraphicsImage *specific = images[static_cast<size_t>(mood)].get();
    if (specific)
        return specific;
    if (mood == PortraitMood::Dead || mood == PortraitMood::Eradicated)
        return nullptr;  // Keep the original death art when no custom death image exists.
    if (mood == PortraitMood::Pain && images[static_cast<size_t>(PortraitMood::Hurt)])
        return images[static_cast<size_t>(PortraitMood::Hurt)].get();
    if (mood == PortraitMood::Unconscious && images[static_cast<size_t>(PortraitMood::Sleep)])
        return images[static_cast<size_t>(PortraitMood::Sleep)].get();
    return images[static_cast<size_t>(PortraitMood::Normal)].get();
}

int PrivatePortraits::loadedSlotCount() const {
    int count = 0;
    for (const auto &slot : portraits)
        count += slot[static_cast<size_t>(PortraitMood::Normal)] != nullptr;
    return count;
}

void PrivatePortraits::releaseRenderIds() {
    for (const auto &slot : portraits)
        for (const auto &image : slot)
            if (image)
                image->releaseRenderId();
}

}  // namespace mm7::mods

namespace mm6::mods {

bool allArtifactsEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM6 && flag && std::string_view(flag) == "1";
}

bool allArtifactsEnabled(GameTitle title) {
    return allArtifactsEnabled(title, std::getenv("ENROTH_MM6_ALL_ARTIFACTS"));
}

bool monsterLootRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM6 && flag && std::string_view(flag) == "1";
}

bool monsterLootRerollEnabled(GameTitle title) {
    return monsterLootRerollEnabled(title, std::getenv("ENROTH_MM6_MONSTER_LOOT_REROLL"));
}

bool chestRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM6 && flag && std::string_view(flag) == "1";
}

bool chestRerollEnabled(GameTitle title) {
    return chestRerollEnabled(title, std::getenv("ENROTH_MM6_CHEST_REROLL")) || monsterLootRerollEnabled(title);
}

}  // namespace mm6::mods

namespace mm8::mods {

bool allArtifactsEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}

bool allArtifactsEnabled(GameTitle title) {
    return allArtifactsEnabled(title, std::getenv("ENROTH_MM8_ALL_ARTIFACTS"));
}

bool storageEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}

bool storageEnabled(GameTitle title) {
    return storageEnabled(title, std::getenv(acceptanceRed("mod-storage") ? "ENROTH_MM8_ALL_ARTIFACTS" : "ENROTH_MM8_STORAGE"));
}

bool dragoonClassEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}

static bool dragoonClassAdopted = false;

bool dragoonClassEnabled(GameTitle title) {
    return (title == GameTitle::MM8 && dragoonClassAdopted) || dragoonClassEnabled(title, std::getenv("ENROTH_MM8_DRAGOON_CLASS"));
}

void setDragoonClassAdopted(bool adopted) {
    dragoonClassAdopted = adopted;
}

bool enhancedMinotaurEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}

bool enhancedMinotaurEnabled(GameTitle title) {
    return enhancedMinotaurEnabled(title, std::getenv("ENROTH_MM8_ENHANCED_MINOTAUR"));
}

bool vendorRefreshEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}

bool vendorRefreshEnabled(GameTitle title) {
    return vendorRefreshEnabled(title, std::getenv("ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"));
}

bool horseshoeSkillPointChoiceEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && (!flag || std::string_view(flag) != "0");
}

bool horseshoeSkillPointChoiceEnabled(GameTitle title) {
    return horseshoeSkillPointChoiceEnabled(title, std::getenv("ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"));
}

bool monsterLootRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}
bool monsterLootRerollEnabled(GameTitle title) {
    return monsterLootRerollEnabled(title, std::getenv("ENROTH_MM8_MONSTER_LOOT_REROLL"));
}
bool chestRerollEnabled(GameTitle title, const char *flag) {
    return title == GameTitle::MM8 && flag && std::string_view(flag) == "1";
}
bool chestRerollEnabled(GameTitle title) {
    return chestRerollEnabled(title, std::getenv("ENROTH_MM8_CHEST_REROLL")) || (!acceptanceRed("mod-reroll") && monsterLootRerollEnabled(title));
}
} // namespace mm8::mods
