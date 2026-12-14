#pragma once

#include <cstddef>
#include <cstring>

// The force gauge of an OSSM with an OSSM HAT, as ForceGauge draws it. The
// OSSM sends its live force reading in the RAD BLE status notification
// ("forceLoad", 0-100) on the same scale as the Force Limit, so the machine
// backs off where the reading meets the limit. No hardware dependencies, so
// it is tested natively.
namespace force_gauge {

inline int clampPercent(int value) {
    return value < 0 ? 0 : (value > 100 ? 100 : value);
}

/// Reads a whole-number value of `key` from a flat JSON object without
/// allocating: this runs for every notification on the BLE task. The bytes
/// need not be terminated. False when the key is missing, the value is not a
/// number (null, a string) or the text is cut off inside it.
inline bool readInt(const char *json, size_t length, const char *key, int &out) {
    if (json == nullptr || key == nullptr) return false;
    const size_t keyLength = std::strlen(key);
    // "key":
    for (size_t i = 0; i + keyLength + 3 <= length; i++) {
        if (json[i] != '"' || std::memcmp(json + i + 1, key, keyLength) != 0 ||
            json[i + 1 + keyLength] != '"')
            continue;
        size_t at = i + keyLength + 2;
        while (at < length && json[at] == ' ') at++;
        if (at >= length || json[at] != ':') continue;
        at++;
        while (at < length && json[at] == ' ') at++;
        bool negative = false;
        if (at < length && json[at] == '-') {
            negative = true;
            at++;
        }
        if (at >= length || json[at] < '0' || json[at] > '9') return false;
        long value = 0;
        while (at < length && json[at] >= '0' && json[at] <= '9') {
            if (value < 100000) value = value * 10 + (json[at] - '0');
            at++;
        }
        // The number must be followed by something: a value cut off by the
        // end of the notification could be the start of a longer one.
        if (at >= length) return false;
        out = static_cast<int>(negative ? -value : value);
        return true;
    }
    return false;
}

/// What to draw inside a bar `innerLength` pixels long.
struct Bar {
    int fill;  // filled pixels from the start
    int tick;  // pixel of the limit tick, -1 when there is no limit
};

/// `load` and `limit` are 0-100; a limit of 100 is off.
inline Bar bar(int load, int limit, int innerLength) {
    if (innerLength < 1) return {0, -1};
    const int fill = (innerLength * clampPercent(load) + 50) / 100;
    if (limit >= 100) return {fill, -1};
    return {fill, ((innerLength - 1) * clampPercent(limit) + 50) / 100};
}

}  // namespace force_gauge
