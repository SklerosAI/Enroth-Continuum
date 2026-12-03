#include "MM8AppearanceRaster.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <ranges>
#include <set>
#include <string>
#include <tuple>
#include <utility>

#include "Utility/Exception.h"

namespace mm8 {
namespace {

struct Projection {
    Sizei source;
    Recti target;

    explicit Projection(Sizei canvas) : source(canvas) {
        if (canvas.w < 1 || canvas.h < 1 || canvas.w > 512 || canvas.h > 512)
            throw Exception("MM8 appearance raster requires a bounded logical canvas");
        const bool widthLimited = appearancePaperdollCanvas.w * canvas.h <= appearancePaperdollCanvas.h * canvas.w;
        const int numerator = widthLimited ? appearancePaperdollCanvas.w : appearancePaperdollCanvas.h;
        const int denominator = widthLimited ? canvas.w : canvas.h;
        const Sizei size(std::max(1, (canvas.w * numerator + denominator / 2) / denominator),
            std::max(1, (canvas.h * numerator + denominator / 2) / denominator));
        target = Recti((appearancePaperdollCanvas.w - size.w) / 2, (appearancePaperdollCanvas.h - size.h) / 2, size.w, size.h);
    }

    int sourceX(int x) const { return ((x - target.x) * 2 + 1) * source.w / (2 * target.w); }
    int sourceY(int y) const { return ((y - target.y) * 2 + 1) * source.h / (2 * target.h); }

    Recti rect(Recti logical) const {
        logical &= Recti(Pointi(), source);
        if (logical.w <= 0 || logical.h <= 0)
            return {};
        int left = target.x + logical.x * target.w / source.w;
        int top = target.y + logical.y * target.h / source.h;
        int right = target.x + ((logical.x + logical.w) * target.w + source.w - 1) / source.w;
        int bottom = target.y + ((logical.y + logical.h) * target.h + source.h - 1) / source.h;
        while (left < right && sourceX(left) < logical.x) ++left;
        while (left < right && sourceX(right - 1) >= logical.x + logical.w) --right;
        while (top < bottom && sourceY(top) < logical.y) ++top;
        while (top < bottom && sourceY(bottom - 1) >= logical.y + logical.h) --bottom;
        const Recti result(left, top, right - left, bottom - top);
        return result;
    }
};

Recti thumbnailRect(Sizei pixels, Recti target) {
    const bool widthLimited = target.w * pixels.h <= target.h * pixels.w;
    const int numerator = widthLimited ? target.w : target.h;
    const int denominator = widthLimited ? pixels.w : pixels.h;
    const Sizei size(std::max(1, pixels.w * numerator / denominator), std::max(1, pixels.h * numerator / denominator));
    return {target.x + (target.w - size.w) / 2, target.y + (target.h - size.h) / 2, size.w, size.h};
}

} // namespace

AppearanceRaster rasterizeAppearanceScene(const AppearanceScene &scene, const AppearanceInventoryIcon &icons, Recti clip) {
    if (scene.layers.empty() || scene.layers.size() > 1024)
        throw Exception("MM8 appearance raster exceeds the selected renderer's layer bound");
    if (clip.w < 1 || clip.h < 1 || (clip & Recti(Pointi(), appearancePaperdollCanvas)) != clip)
        throw Exception("MM8 appearance raster requires a nonempty clip within the native canvas");
    const Projection projection(scene.canvas);
    AppearanceRaster result;
    std::set<int> owners;
    std::set<int> visibleOwners;
    std::set<std::string> poses;
    std::set<std::string> visiblePoses;
    using Key = std::tuple<std::uintptr_t, bool, int, int, int, int, int, int>;
    std::map<Key, int> tiles;
    for (const auto &layer : scene.layers) {
        if (layer.equipment)
            owners.insert(layer.equipment->inventoryIndex);
        else
            poses.insert(layer.pose);
        RgbaImageView source;
        Recti bounds;
        Recti iconTarget;
        std::optional<Recti> hitRect;
        bool thumbnail = false;
        Pointi imagePosition;
        if (const auto *image = std::get_if<AppearanceImageLayer>(&layer.content)) {
            source = scene.catalog.image(image->art);
            imagePosition = image->position;
            if (imagePosition.x < -512 || imagePosition.y < -512 || imagePosition.x > 511 || imagePosition.y > 511)
                throw Exception("MM8 appearance raster has an unbounded image position");
            bounds = projection.rect(Recti(imagePosition, source.size())) & clip;
            if (image->rectangularHit)
                hitRect = bounds;
        } else {
            if (!layer.equipment || !icons)
                throw Exception("MM8 appearance thumbnail requires its exact equipped owner and native icon provider");
            source = icons(layer.equipment->nativeItem);
            if (!source || source.width() < 1 || source.height() < 1 || source.width() > 512 || source.height() > 512 ||
                std::ranges::none_of(source.pixels(), [](Color pixel) { return pixel.a != 0; }))
                throw Exception("MM8 appearance thumbnail requires a bounded visible native inventory icon");
            const Recti target = projection.rect(std::get<Recti>(layer.content));
            if (target.w <= 0 || target.h <= 0)
                continue;
            iconTarget = thumbnailRect(source.size(), target);
            bounds = iconTarget & clip;
            hitRect = target & clip;
            thumbnail = true;
        }
        if (bounds.w <= 0 || bounds.h <= 0)
            continue;
        const Key key{reinterpret_cast<std::uintptr_t>(source.pixels().data()), thumbnail,
            thumbnail ? iconTarget.x : imagePosition.x, thumbnail ? iconTarget.y : imagePosition.y,
            thumbnail ? iconTarget.w : source.width(), thumbnail ? iconTarget.h : source.height(), source.width(), source.height()};
        auto found = tiles.find(key);
        if (found == tiles.end()) {
            RgbaImage pixels = RgbaImage::uninitialized(bounds.size());
            bool visible = false;
            for (int y = 0; y < bounds.h; ++y) {
                for (int x = 0; x < bounds.w; ++x) {
                    const Pointi point = bounds.topLeft() + Pointi(x, y);
                    const Pointi sample = thumbnail ? Pointi(
                        ((point.x - iconTarget.x) * 2 + 1) * source.width() / (2 * iconTarget.w),
                        ((point.y - iconTarget.y) * 2 + 1) * source.height() / (2 * iconTarget.h)) :
                        Pointi(projection.sourceX(point.x), projection.sourceY(point.y)) - imagePosition;
                    const Color pixel = source[sample];
                    pixels[y][x] = pixel;
                    visible |= pixel.a != 0;
                }
            }
            const int index = visible ? static_cast<int>(result.images.size()) : -1;
            if (visible)
                result.images.push_back(std::move(pixels));
            found = tiles.emplace(key, index).first;
        }
        if (found->second < 0)
            continue;
        const int owner = layer.equipment ? layer.equipment->inventoryIndex : -1;
        result.layers.push_back({found->second, bounds.topLeft(), owner, hitRect});
        if (layer.equipment)
            visibleOwners.insert(owner);
        else
            visiblePoses.insert(layer.pose);
    }
    if (owners != visibleOwners || poses != visiblePoses)
        throw Exception("MM8 appearance projection would hide an equipped item or required body pose outside the figure viewport");
    return result;
}

int appearanceRasterItemAt(std::span<const AppearanceRasterLayer> layers, std::span<const RgbaImageView> images, Pointi point) {
    if (!appearancePaperdollClip.contains(point))
        return -1;
    for (const auto &layer : layers | std::views::reverse) {
        if (layer.inventoryIndex < 0)
            continue;
        if (layer.imageIndex < 0 || std::cmp_greater_equal(layer.imageIndex, images.size()))
            throw Exception("MM8 appearance raster has no matching owned image");
        if (layer.hitRect) {
            if (layer.hitRect->contains(point))
                return layer.inventoryIndex;
        } else {
            const auto image = images[layer.imageIndex];
            const Pointi local = point - layer.position;
            if (image.geometry().contains(local) && image[local].a)
                return layer.inventoryIndex;
        }
    }
    return -1;
}

} // namespace mm8
