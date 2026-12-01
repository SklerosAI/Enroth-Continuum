#include "MM8Currency.h"

#include <cstddef>

namespace mm8 {

uint32_t parseBankCurrency(std::string_view text) {
    size_t index = 0;
    while (index < text.size() && (text[index] == ' ' || text[index] == '\t' || text[index] == '\n' ||
        text[index] == '\r' || text[index] == '\v' || text[index] == '\f'))
        ++index;
    bool negative = false;
    if (index < text.size() && (text[index] == '+' || text[index] == '-'))
        negative = text[index++] == '-';
    uint32_t result = 0;
    while (index < text.size() && text[index] >= '0' && text[index] <= '9')
        result = result * 10u + static_cast<unsigned>(text[index++] - '0');
    return negative ? 0u - result : result;
}

} // namespace mm8
