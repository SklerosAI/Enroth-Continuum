#pragma once

#include <string_view>

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Utility/Memory/Blob.h"

inline constexpr std::string_view MM8_SAVE_THUMBNAIL_ENTRY = "image.pcx";
inline constexpr Sizei MM8_SAVE_THUMBNAIL_SIZE(260, 160);

/** Native MM8 save preview only; rejects nonnative dimensions before decoding pixels or allocating a texture. */
RgbaImage decodeMM8SaveThumbnail(const Blob &bytes);

/** Encodes an explicitly supplied native-size world view. No renderer, game state or file IO. */
Blob encodeMM8SaveThumbnail(RgbaImageView image);
