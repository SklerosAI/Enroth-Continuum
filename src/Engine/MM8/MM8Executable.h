#pragma once

#include "Library/Pe/PeImage.h"

#include "Utility/Memory/Blob.h"

namespace mm8 {

/**
 * `MM8-Rel.exe` of the GOG release of Might and Magic VIII, version 1.0. Its data section holds the class, skill and
 * spell tables the MM8 runtime plays by. Addresses are virtual addresses, as the original code uses them. They are
 * not the addresses of the version 1.1 `mm8.exe` that MMExtension documents.
 */
class Executable : public PeImage {
 public:
    /**
     * @param image                     Contents of `MM8-Rel.exe`.
     * @throws Exception                When `image` is not the GOG 1.0 `MM8-Rel.exe`. The message names the launcher,
     *                                  the encrypted `MM8.ICD` or the GrayFace 1.1 `mm8.exe` when it is one of those.
     */
    explicit Executable(Blob image);
};

/**
 * @return                              `MM8-Rel.exe` from the game data folder, read and checked on first use.
 */
const Executable &executable();

} // namespace mm8
