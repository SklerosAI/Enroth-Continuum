#include "MM8PcNames.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Classes.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"

namespace mm8 {

const std::vector<std::string> &PcNames::names(Class classType, Sex sex) const {
    std::optional<int> nativeClassType = nativeClass(classType);
    if (!nativeClassType)
        throw Exception("Class {} isn't an MM8 class", std::to_underlying(classType));

    // MM8-Rel.exe picks the column by class family.
    static constexpr std::array<int, 8> maleColumns = {6, 0, 0, 4, 4, 2, 6, 7};
    static constexpr std::array<int, 8> femaleColumns = {5, 1, 1, 4, 4, 3, 5, 7};
    const int family = *nativeClassType / 2;
    return columns[sex == SEX_FEMALE ? femaleColumns[family] : maleColumns[family]];
}

PcNames parsePcNames(const Blob &pcNames) {
    std::vector<std::string_view> lines = split(pcNames.str()).by("\r\n");
    if (!lines.empty() && lines.back().empty())
        lines.pop_back();
    std::vector<std::vector<std::string_view>> rows;
    for (std::string_view line : lines)
        rows.push_back(split(line).by('\t'));

    PcNames result;
    for (int column = 0; column < kPcNameColumnCount; column++) {
        for (size_t row = 1; row < rows.size(); row++) {
            if (rows[row].size() <= static_cast<size_t>(column))
                throw Exception("pcnames.txt row {} has {} cells, column {} is missing", row, rows[row].size(), column);
            std::string name = unquote(rows[row][column]);
            if (name.empty() || ascii::noCaseEquals(name, "*end"))
                break;
            result.columns[column].push_back(std::move(name));
        }
        if (result.columns[column].empty())
            throw Exception("pcnames.txt column {} has no names", column);
    }
    return result;
}

} // namespace mm8
