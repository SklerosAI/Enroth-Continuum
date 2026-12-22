#include "MM7DataFixes.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

static constexpr size_t kTunnelsToEeofolEvent451X = 747; // Target x of the event's MoveToMap record.

/**
 * @param original                      Tunnels to Eeofol's event script as shipped.
 * @return                              The script with event 451 pointed at a floor, or empty for any other data.
 */
static std::optional<std::string> tunnelsToEeofolFix(std::string_view original) {
    if (original.size() != 900 || sha256(original) != "aa6fbc7f47dc894466fc841da5c2943f439b76ba6b24ba07bb14196a34b9703c")
        return std::nullopt;
    // Event 451 sends the party to x 1664, where the map has no floor. At x -1664 it lands one over a floor.
    std::string result(original);
    result.replace(kTunnelsToEeofolEvent451X, 4, "\x80\xF9\xFF\xFF", 4);
    return result;
}

std::optional<std::string> mm7::patchedDataFile(GameTitle gameTitle, std::string_view filename, std::string_view original) {
    if (gameTitle != GameTitle::MM7)
        return std::nullopt;
    if (ascii::noCaseEquals(filename, "d36-unpatched.evt"))
        return tunnelsToEeofolFix(original);
    return std::nullopt;
}
