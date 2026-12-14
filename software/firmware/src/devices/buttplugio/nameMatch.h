#ifndef BUTTPLUGIO_NAME_MATCH_H
#define BUTTPLUGIO_NAME_MATCH_H

#include <cstddef>

// Matching an advertised Bluetooth name against the name patterns of a
// Buttplug protocol file ("LVS-*"). Pure, covered natively by
// test/test_peripheral_data.
namespace buttplug {

// The longest name pattern kept from a protocol file.
constexpr std::size_t MAX_NAME_PATTERN_LENGTH = 96;

inline bool isLineBreak(const char character) {
    return character == '\n' || character == '\r';
}

// '*' stands for any run of characters other than a line break, as ".*" did
// when the patterns were regular expressions; every other character stands
// only for itself. No allocation and no recursion; a failed '*' is retried
// one character further, so the work is bounded by the product of the two
// lengths.
inline bool matchesNamePattern(const char *pattern, const char *name) {
    if (pattern == nullptr || name == nullptr) return false;
    const char *star = nullptr;
    const char *starName = nullptr;
    while (*name != '\0') {
        if (*pattern == '*') {
            star = pattern++;
            starName = name;
        } else if (*pattern != '\0' && *pattern == *name) {
            ++pattern;
            ++name;
        } else if (star != nullptr && !isLineBreak(*starName)) {
            pattern = star + 1;
            name = ++starName;
        } else {
            return false;
        }
    }
    while (*pattern == '*') ++pattern;
    return *pattern == '\0';
}

// A name pattern the registry keeps: 1 to 96 characters without a line
// break (none of the shipped names has one).
inline bool isNamePattern(const char *pattern) {
    if (pattern == nullptr || pattern[0] == '\0') return false;
    for (std::size_t length = 0; pattern[length] != '\0'; ++length) {
        if (length == MAX_NAME_PATTERN_LENGTH || isLineBreak(pattern[length]))
            return false;
    }
    return true;
}

}  // namespace buttplug

#endif  // BUTTPLUGIO_NAME_MATCH_H
