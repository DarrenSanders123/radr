#pragma once
// NVS stand-in: one map for every namespace, inspected by the fixture.
#include <cstring>
#include <map>
#include <string>

#include "Arduino.h"

inline std::map<std::string, std::string> fixturePreferences;

struct Preferences {
    bool begin(const char *, bool) { return true; }
    void end() {}
    String getString(const char *key, const char *fallback) {
        const auto found = fixturePreferences.find(key);
        return found == fixturePreferences.end() ? String(fallback)
                                                 : String(found->second);
    }
    size_t putString(const char *key, const char *value) {
        fixturePreferences[key] = value;
        return std::strlen(value);
    }
    bool remove(const char *key) { return fixturePreferences.erase(key) > 0; }
};
