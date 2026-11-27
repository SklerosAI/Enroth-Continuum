#pragma once

#include "Library/Pe/PeImage.h"

#include "Utility/Memory/Blob.h"

namespace mm6 {

/**
 * `MM6.exe` of the GOG release of Might and Magic VI, version 1.2. Its data sections hold the tables the MM6 runtime
 * plays by: class creation arrays, spell costs and recovery, house rooms, transport routes and shop stock. Addresses
 * are virtual addresses, as the original code uses them.
 */
class Executable : public PeImage {
 public:
    /**
     * @param image                     Contents of `MM6.exe`.
     * @throws Exception                When `image` is not the GOG 1.2 `MM6.exe`.
     */
    explicit Executable(Blob image);
};

/**
 * @return                              `MM6.exe` from the game data folder, read and checked on first use.
 */
const Executable &executable();

} // namespace mm6
