#include "Engine/Graphics/Image.h"

#include <cassert>
#include <utility>
#include <memory>
#include <string>

#include "Engine/Graphics/ImageLoader.h"
#include "Engine/Graphics/Renderer/Renderer.h"

GraphicsImage::GraphicsImage() = default;

GraphicsImage::~GraphicsImage() {
    if (render) // GPU textures go away with the GL context once the renderer is shut down.
        releaseRenderId();
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(RgbaImage image) {
    std::unique_ptr<GraphicsImage> result(new GraphicsImage());
    result->_size = image.size();
    result->_rgba = std::move(image);
    result->_renderId = render->CreateTexture(*result->_rgba);
    return result;
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(int width, int height) {
    assert(width > 0 && height > 0);
    return Create(RgbaImage::solid(Color(), width, height));
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(Sizei size) {
    return Create(size.w, size.h);
}

std::unique_ptr<GraphicsImage> GraphicsImage::Create(std::unique_ptr<ImageLoader> loader) {
    std::unique_ptr<GraphicsImage> result(new GraphicsImage());
    result->_name = loader->name();
    result->_loader = std::move(loader);
    return result;
}

std::unique_ptr<GraphicsImage> GraphicsImage::CreateIndexed(std::unique_ptr<ImageLoader> loader) {
    auto result = Create(std::move(loader));
    result->_indexed = true;
    return result;
}

int GraphicsImage::width() {
    return size().w;
}

int GraphicsImage::height() {
    return size().h;
}

Sizei GraphicsImage::size() {
    if (!_size)
        _size = _loader->loadSize();
    return *_size;
}

RgbaImage &GraphicsImage::rgba() {
    if (!_rgba) {
        if (_indexed) {
            GrayscaleImageView source = indices();
            _rgba = source ? RgbaImage::uninitialized(source.size()) : RgbaImage();
            for (size_t i = 0; i < source.pixels().size(); i++) {
                uint8_t index = source.pixels()[i];
                _rgba->pixels()[i] = Color(index, 0, 0, index ? 255 : 0);
            }
        } else {
            _rgba = _loader->loadRgba();
        }
        assert(!_size || _rgba->size() == *_size);
        _size = _rgba->size();
    }
    return *_rgba;
}

GrayscaleImageView GraphicsImage::indices() {
    assert(_indexed);
    if (!_indices) {
        _indices = _loader->loadIndices();
        assert(!_size || _indices->size() == *_size);
        _size = _indices->size();
    }
    return *_indices;
}

bool GraphicsImage::isPixelNonzero(Pointi point) {
    if (_indexed && !_rgba)
        return indices()[point] != 0;
    return rgba()[point] != Color();
}

size_t GraphicsImage::retainedPixelBytes() const {
    return (_rgba ? _rgba->pixels().size() * sizeof(Color) : 0) +
           (_indices ? _indices->pixels().size() : 0);
}

const std::string &GraphicsImage::name() {
    return _name;
}

[[nodiscard]] TextureRenderId GraphicsImage::renderId() {
    if (!_renderId) {
        // An explicitly requested mutable RGBA view takes precedence over the compact source.
        if (_indexed && !_rgba)
            _renderId = render->CreateIndexedTexture(indices());
        else
            _renderId = render->CreateTexture(rgba());
    }

    return _renderId;
}

void GraphicsImage::releaseRenderId() {
    if (!_renderId)
        return;

    render->DeleteTexture(_renderId);
    _renderId = TextureRenderId();
}
