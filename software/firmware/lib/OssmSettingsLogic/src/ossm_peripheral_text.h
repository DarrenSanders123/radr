#pragma once

#include <cstddef>

// Checks on the text an OSSM sends over Bluetooth before the remote keeps,
// shows or forwards it. Pure, covered natively by test_ossm_state_parser.
// The formats match what OSSM firmware itself accepts from the dashboard
// (OSSM pairing_logic.h and FirmwareUpdateProtocol.h).
namespace ossm_text {

// The dashboard issues 6-character pairing codes of capital letters and
// digits; the OSSM accepts 4 to 12 of them.
constexpr std::size_t MIN_PAIRING_CODE_LENGTH = 4;
constexpr std::size_t MAX_PAIRING_CODE_LENGTH = 12;
// The longest firmware version shown on the update page.
constexpr std::size_t MAX_VERSION_LENGTH = 32;
// State names ("simplePenetration.preflight" is 27) and error codes
// ("install-failed").
constexpr std::size_t MAX_STATE_NAME_LENGTH = 64;
constexpr std::size_t MAX_ERROR_CODE_LENGTH = 32;
// Stroke Engine patterns: the OSSM has 7, with names of up to 16 characters
// and descriptions of up to 65.
constexpr std::size_t MAX_PATTERNS = 16;
constexpr int MAX_PATTERN_INDEX = 63;
constexpr std::size_t MAX_PATTERN_NAME_LENGTH = 32;
constexpr std::size_t MAX_PATTERN_DESCRIPTION_LENGTH = 100;

inline bool isDigit(const char character) {
    return character >= '0' && character <= '9';
}

inline bool isLetterOrDigit(const char character) {
    return isDigit(character) || (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z');
}

inline bool isPairingCodeCharacter(const char character) {
    return isDigit(character) || (character >= 'A' && character <= 'Z');
}

inline bool isNameCharacter(const char character) {
    return isLetterOrDigit(character) || character == '.' ||
           character == '-' || character == '_';
}

inline bool isPrintableAscii(const char character) {
    return character >= 0x20 && character <= 0x7e;
}

// Whether `text` is 1 to `maxLength` characters, each accepted by `allowed`.
// Reads no further than one character past `maxLength`. False for null.
template <typename Allowed>
inline bool isBoundedText(const char *text, std::size_t maxLength,
                          Allowed allowed) {
    if (text == nullptr || text[0] == '\0') return false;
    for (std::size_t length = 0; text[length] != '\0'; ++length) {
        if (length == maxLength || !allowed(text[length])) return false;
    }
    return true;
}

// 4 to 12 characters of [A-Z0-9].
inline bool isPairingCode(const char *code) {
    if (!isBoundedText(code, MAX_PAIRING_CODE_LENGTH, isPairingCodeCharacter))
        return false;
    std::size_t length = 0;
    while (code[length] != '\0') ++length;
    return length >= MIN_PAIRING_CODE_LENGTH;
}

inline bool isVersionSuffixCharacter(const char character) {
    return isLetterOrDigit(character) || character == '.' ||
           character == '-' || character == '+';
}

// MAJOR.MINOR.PATCH, optionally followed by '-' or '+' and a non-empty
// suffix of [0-9A-Za-z.+-], at most 32 characters in all.
inline bool isVersion(const char *version) {
    if (!isBoundedText(version, MAX_VERSION_LENGTH, isVersionSuffixCharacter))
        return false;
    int dots = 0;
    bool digitInPart = false;
    std::size_t index = 0;
    for (; version[index] != '\0'; ++index) {
        const char character = version[index];
        if (character == '.') {
            if (!digitInPart || ++dots > 2) return false;
            digitInPart = false;
        } else if (character == '+' || character == '-') {
            break;
        } else if (isDigit(character)) {
            digitInPart = true;
        } else {
            return false;
        }
    }
    if (dots != 2 || !digitInPart) return false;
    // A suffix needs at least one character after its '-' or '+'.
    return version[index] == '\0' || version[index + 1] != '\0';
}

// "menu.idle", "pairing.success.idle": 1 to 64 of [A-Za-z0-9._-].
inline bool isStateName(const char *state) {
    return isBoundedText(state, MAX_STATE_NAME_LENGTH, isNameCharacter);
}

// "wifi", "low-memory": 1 to 32 of [A-Za-z0-9._-].
inline bool isErrorCode(const char *code) {
    return isBoundedText(code, MAX_ERROR_CODE_LENGTH, isNameCharacter);
}

// A pattern name or description: printable ASCII, the characters the
// remote's fonts draw.
inline bool isPatternName(const char *name) {
    return isBoundedText(name, MAX_PATTERN_NAME_LENGTH, isPrintableAscii);
}

inline bool isPatternDescription(const char *description) {
    return isBoundedText(description, MAX_PATTERN_DESCRIPTION_LENGTH,
                         isPrintableAscii);
}

}  // namespace ossm_text
