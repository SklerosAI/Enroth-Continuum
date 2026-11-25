#pragma once

#include <optional>
#include <string>

#include "Engine/GameTitle.h"

#include "MM6SaveContainer.h"

namespace mm6 {

/**
 * @param lastTownMap                   File name of the town Town Portal takes the party to, empty for none yet.
 * @param title                         Game title, only MM6 is accepted.
 * @return                              Optional `LTWN` section, or `std::nullopt` for a party that never walked into a
 *                                      house in a town, which saves the same bytes as before the section existed.
 */
std::optional<SaveSection> encodeLastTownSection(const std::string &lastTownMap, GameTitle title);

/**
 * @param container                     Container with at most one `LTWN` section.
 * @param title                         Game title, only MM6 is accepted.
 * @return                              The town's lower-case map file name, empty when the section is absent. Throws
 *                                      for a malformed section.
 */
std::string decodeLastTownSection(const SaveContainer &container, GameTitle title);

} // namespace mm6
