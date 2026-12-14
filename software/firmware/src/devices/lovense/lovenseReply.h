#ifndef LOVENSE_REPLY_H
#define LOVENSE_REPLY_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

// Replies a Lovense toy sends on its "rx" characteristic. Pure, covered
// natively by test/test_peripheral_data.
namespace lovense {

// As much of a notification as the remote keeps. A "DeviceType;" reply is
// about 20 characters ("C:11:0082059AD3BD;").
constexpr std::size_t MAX_REPLY_LENGTH = 32;

// A fixed-size copy, so a notification passes to the connection task
// through a FreeRTOS queue without touching the heap.
struct Reply {
    uint8_t length = 0;
    char text[MAX_REPLY_LENGTH] = {};
};

inline Reply makeReply(const uint8_t *data, std::size_t length) {
    Reply reply;
    if (data == nullptr) return reply;
    reply.length = static_cast<uint8_t>(
        length < MAX_REPLY_LENGTH ? length : MAX_REPLY_LENGTH);
    std::memcpy(reply.text, data, reply.length);
    return reply;
}

// Device type identifiers in lovense.json are 1 to 6 characters ("C",
// "EI-FW3").
constexpr std::size_t MAX_IDENTIFIER_LENGTH = 16;

inline bool isIdentifierCharacter(const char character) {
    return (character >= '0' && character <= '9') ||
           (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') || character == '-';
}

// The device type in a "DeviceType;" reply: the text before the first ':',
// or the first character when there is none. "" (the protocol's defaults)
// when that is not 1 to 16 of [A-Za-z0-9-].
inline std::string identifierFromReply(const char *text, std::size_t length) {
    if (text == nullptr || length == 0) return "";
    std::size_t end = 0;
    while (end < length && text[end] != ':') ++end;
    if (end == length) end = 1;
    if (end == 0 || end > MAX_IDENTIFIER_LENGTH) return "";
    for (std::size_t i = 0; i < end; ++i) {
        if (!isIdentifierCharacter(text[i])) return "";
    }
    return std::string(text, end);
}

}  // namespace lovense

#endif  // LOVENSE_REPLY_H
