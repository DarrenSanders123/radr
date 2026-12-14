#include <unity.h>

#include <ArduinoJson.h>

#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "devices/buttplugio/drivenProtocols.h"
#include "devices/buttplugio/nameMatch.h"
#include "devices/lovense/lovenseReply.h"

using buttplug::matchesNamePattern;

void setUp() {}
void tearDown() {}

namespace {

// data/ of this PlatformIO project: the tests run from the project
// directory; the path next to this file is the fallback.
std::string dataPath(const std::string &relative) {
    const std::string fromProject = "data" + relative;
    if (std::ifstream(fromProject).good()) return fromProject;
    std::string here = __FILE__;
    here = here.substr(0, here.find_last_of("/\\"));
    return here + "/../../data" + relative;
}

bool readJson(const std::string &relative, JsonDocument &doc) {
    std::ifstream file(dataPath(relative));
    if (!file.good()) return false;
    return deserializeJson(doc, file) == DeserializationError::Ok;
}

struct ShippedData {
    // registry.json: service UUID -> protocol files
    std::map<std::string, std::vector<std::string>> registry;
    // protocol file -> name patterns (communication[0].btle.names)
    std::map<std::string, std::vector<std::string>> names;
};

const ShippedData &shipped() {
    static ShippedData data;
    static bool loaded = false;
    if (loaded) return data;
    loaded = true;
    JsonDocument registry;
    TEST_ASSERT_TRUE_MESSAGE(readJson("/registry.json", registry),
                             "data/registry.json");
    for (JsonPairConst entry : registry.as<JsonObjectConst>()) {
        for (JsonVariantConst file : entry.value().as<JsonArrayConst>()) {
            const std::string path = file.as<const char *>();
            data.registry[entry.key().c_str()].push_back(path);
            if (data.names.count(path) != 0) continue;
            JsonDocument protocol;
            TEST_ASSERT_TRUE_MESSAGE(readJson(path, protocol), path.c_str());
            std::vector<std::string> &patterns = data.names[path];
            for (JsonVariantConst name :
                 protocol["communication"][0]["btle"]["names"].as<JsonArrayConst>()) {
                patterns.push_back(name.as<const char *>());
            }
        }
    }
    return data;
}

// How names were matched before: the name as a regular expression with '*'
// turned into ".*", anchored at both ends.
std::regex previousExpression(const std::string &pattern) {
    std::string expression;
    for (const char character : pattern) {
        if (character == '*') {
            expression += ".*";
        } else {
            expression += character;
        }
    }
    return std::regex("^" + expression + "$");
}

bool hasRegexSyntax(const std::string &pattern) {
    return pattern.find_first_of("\\.[](){}+?^$|") != std::string::npos;
}

std::vector<std::string> probesFor(const std::string &pattern) {
    std::vector<std::string> probes = {pattern, pattern + "x", "x" + pattern,
                                       pattern.substr(0, pattern.size() - 1),
                                       "", "LVS-", "LVS-Lush3", "LOVE-01"};
    std::string filled;
    for (const char *fill : {"", "A", "abc-123", " ", "\n", "x\ny", "\r"}) {
        filled.clear();
        for (const char character : pattern) {
            if (character == '*') {
                filled += fill;
            } else {
                filled += character;
            }
        }
        probes.push_back(filled);
    }
    probes.push_back(pattern + "\n");
    probes.push_back("\n" + pattern);
    return probes;
}

bool listed(const std::string &uuid, const std::string &name) {
    const ShippedData &data = shipped();
    const auto entry = data.registry.find(uuid);
    if (entry == data.registry.end()) return false;
    JsonDocument files;
    JsonArray array = files.to<JsonArray>();
    for (const std::string &file : entry->second) array.add(file);
    const int protocol = buttplug::drivenProtocolFor(array);
    if (protocol < 0) return false;
    for (const std::string &pattern :
         data.names.at(buttplug::DRIVEN_PROTOCOL_FILES[protocol])) {
        if (buttplug::isNamePattern(pattern.c_str()) &&
            matchesNamePattern(pattern.c_str(), name.c_str()))
            return true;
    }
    return false;
}

}  // namespace

void test_wildcard_matching() {
    TEST_ASSERT_TRUE(matchesNamePattern("LVS-*", "LVS-"));
    TEST_ASSERT_TRUE(matchesNamePattern("LVS-*", "LVS-Hush"));
    TEST_ASSERT_FALSE(matchesNamePattern("LVS-*", "LVS"));
    TEST_ASSERT_FALSE(matchesNamePattern("LVS-*", "xLVS-Hush"));
    TEST_ASSERT_FALSE(matchesNamePattern("LVS-*", "lvs-hush"));
    TEST_ASSERT_TRUE(matchesNamePattern("Kiiroo", "Kiiroo"));
    TEST_ASSERT_FALSE(matchesNamePattern("Kiiroo", "Kiiroo2"));
    TEST_ASSERT_TRUE(matchesNamePattern("*", ""));
    TEST_ASSERT_TRUE(matchesNamePattern("a*b*c", "aXXbYYc"));
    TEST_ASSERT_TRUE(matchesNamePattern("a*b*c", "abbbc"));
    TEST_ASSERT_FALSE(matchesNamePattern("a*b*c", "aXXbYY"));
    TEST_ASSERT_FALSE(matchesNamePattern("", "a"));
    TEST_ASSERT_TRUE(matchesNamePattern("", ""));
    TEST_ASSERT_FALSE(matchesNamePattern(nullptr, "a"));
    TEST_ASSERT_FALSE(matchesNamePattern("a", nullptr));
    // A '*' never spans a line break, as ".*" did not.
    TEST_ASSERT_FALSE(matchesNamePattern("LVS-*", "LVS-a\nb"));
    TEST_ASSERT_FALSE(matchesNamePattern("*", "\r"));
}

void test_other_characters_match_only_themselves() {
    // Regular expression syntax in a protocol name is part of the name.
    TEST_ASSERT_TRUE(matchesNamePattern("Onyx+", "Onyx+"));
    TEST_ASSERT_FALSE(matchesNamePattern("Onyx+", "Onyxx"));
    TEST_ASSERT_TRUE(matchesNamePattern("AC695X_1(BLE)", "AC695X_1(BLE)"));
    TEST_ASSERT_FALSE(matchesNamePattern("AC695X_1(BLE)", "AC695X_1BLE"));
    TEST_ASSERT_FALSE(matchesNamePattern("Realm1.1", "Realm1x1"));
    TEST_ASSERT_FALSE(matchesNamePattern("AB Shutter3 [Aogu BLE Device]", "AB Shutter3 A"));
}

void test_long_names_are_matched_quickly() {
    // Work is bounded by the product of the lengths; no backtracking blow-up.
    const std::string name(4000, 'a');
    TEST_ASSERT_FALSE(matchesNamePattern("*a*a*a*a*a*a*a*a*b", name.c_str()));
    TEST_ASSERT_TRUE(matchesNamePattern("*a*a*a*a*a*a*a*a*a", name.c_str()));
}

void test_name_patterns_the_registry_keeps() {
    TEST_ASSERT_TRUE(buttplug::isNamePattern("LVS-*"));
    TEST_ASSERT_TRUE(buttplug::isNamePattern(std::string(96, 'n').c_str()));
    TEST_ASSERT_FALSE(buttplug::isNamePattern(std::string(97, 'n').c_str()));
    TEST_ASSERT_FALSE(buttplug::isNamePattern(""));
    TEST_ASSERT_FALSE(buttplug::isNamePattern(nullptr));
    TEST_ASSERT_FALSE(buttplug::isNamePattern("LVS-\n*"));
}

void test_shipped_names_match_as_they_did_with_regular_expressions() {
    const ShippedData &data = shipped();
    std::set<std::string> patterns;
    for (const auto &file : data.names) {
        for (const std::string &name : file.second) patterns.insert(name);
    }
    TEST_ASSERT_TRUE(patterns.size() > 500);
    std::vector<std::string> allNames(patterns.begin(), patterns.end());
    std::size_t compared = 0;
    std::size_t literal = 0;
    for (const std::string &pattern : patterns) {
        TEST_ASSERT_TRUE_MESSAGE(buttplug::isNamePattern(pattern.c_str()),
                                 pattern.c_str());
        if (hasRegexSyntax(pattern)) {
            // Found literally now; as an expression it did not match itself
            // or matched other names.
            TEST_ASSERT_TRUE_MESSAGE(
                matchesNamePattern(pattern.c_str(), pattern.c_str()), pattern.c_str());
            literal++;
            continue;
        }
        const std::regex expression = previousExpression(pattern);
        std::vector<std::string> probes = probesFor(pattern);
        probes.insert(probes.end(), allNames.begin(), allNames.end());
        for (const std::string &probe : probes) {
            const bool before = std::regex_match(probe, expression);
            const bool now = matchesNamePattern(pattern.c_str(), probe.c_str());
            if (before != now) {
                TEST_FAIL_MESSAGE((pattern + " vs " + probe).c_str());
            }
            compared++;
        }
    }
    TEST_ASSERT_TRUE(compared > 300000);
    // The names with regular expression syntax ("Onyx+", "Realm1.1", ...).
    TEST_ASSERT_EQUAL(15, literal);
}

void test_only_the_lovense_protocol_is_driven() {
    TEST_ASSERT_EQUAL(1, buttplug::DRIVEN_PROTOCOL_COUNT);
    TEST_ASSERT_EQUAL(0, buttplug::drivenProtocolIndex("/protocols/lovense.json"));
    TEST_ASSERT_EQUAL(-1, buttplug::drivenProtocolIndex("/protocols/satisfyer.json"));
    TEST_ASSERT_EQUAL(-1, buttplug::drivenProtocolIndex("/protocols/lovense-connect-service.json"));
    TEST_ASSERT_EQUAL(-1, buttplug::drivenProtocolIndex(nullptr));
}

void test_registered_services_are_the_lovense_services() {
    const ShippedData &data = shipped();
    std::size_t driven = 0;
    for (const auto &entry : data.registry) {
        JsonDocument files;
        JsonArray array = files.to<JsonArray>();
        bool lovense = false;
        for (const std::string &file : entry.second) {
            array.add(file);
            lovense = lovense || file == "/protocols/lovense.json";
        }
        const int protocol = buttplug::drivenProtocolFor(array);
        TEST_ASSERT_EQUAL_MESSAGE(lovense ? 0 : -1, protocol, entry.first.c_str());
        if (protocol >= 0) driven++;
    }
    TEST_ASSERT_EQUAL(91, data.registry.size());
    TEST_ASSERT_EQUAL(36, driven);
}

void test_driven_protocols_name_tx_and_rx_for_every_service() {
    for (const char *file : buttplug::DRIVEN_PROTOCOL_FILES) {
        JsonDocument protocol;
        TEST_ASSERT_TRUE_MESSAGE(readJson(file, protocol), file);
        JsonObjectConst services = protocol["communication"][0]["btle"]["services"];
        TEST_ASSERT_FALSE(services.isNull());
        for (JsonPairConst service : services) {
            TEST_ASSERT_TRUE_MESSAGE(service.value()["tx"].is<const char *>(),
                                     service.key().c_str());
            TEST_ASSERT_TRUE_MESSAGE(service.value()["rx"].is<const char *>(),
                                     service.key().c_str());
            TEST_ASSERT_EQUAL_MESSAGE(1, shipped().registry.count(service.key().c_str()),
                                      service.key().c_str());
        }
    }
}

void test_generic_services_are_listed_only_with_a_lovense_name() {
    const std::string deviceInformation = "0000180a-0000-1000-8000-00805f9b34fb";
    const std::string battery = "0000180f-0000-1000-8000-00805f9b34fb";
    const std::string ffe0 = "0000ffe0-0000-1000-8000-00805f9b34fb";
    const std::string fff0 = "0000fff0-0000-1000-8000-00805f9b34fb";
    const std::string nordicUart = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
    for (const std::string &uuid : {deviceInformation, battery, ffe0}) {
        TEST_ASSERT_FALSE(listed(uuid, "LVS-Hush"));
        TEST_ASSERT_FALSE(listed(uuid, "HC-08"));
        TEST_ASSERT_FALSE(listed(uuid, "SVAKOM"));
    }
    for (const std::string &uuid : {fff0, nordicUart}) {
        TEST_ASSERT_TRUE(listed(uuid, "LVS-Hush"));
        TEST_ASSERT_TRUE(listed(uuid, "LOVE-01"));
        TEST_ASSERT_FALSE(listed(uuid, ""));
        TEST_ASSERT_FALSE(listed(uuid, "Nordic_UART"));
        TEST_ASSERT_FALSE(listed(uuid, "HMSoft"));
        TEST_ASSERT_FALSE(listed(uuid, "lvs-hush"));
        TEST_ASSERT_FALSE(listed(uuid, "J-Lo"));
    }
    TEST_ASSERT_TRUE(listed("50300001-0024-4bd4-bbd5-a6920e4c5653", "LVS-Lush3"));
    TEST_ASSERT_FALSE(listed("50300001-0024-4bd4-bbd5-a6920e4c5653", "Lush"));
    TEST_ASSERT_FALSE(listed("51361500-c5e7-47c7-8a6e-47ebc99d80e8", "SF Love"));
}

void test_lovense_device_type_reply() {
    using lovense::identifierFromReply;
    const auto id = [](const char *text) {
        return identifierFromReply(text, std::strlen(text));
    };
    TEST_ASSERT_EQUAL_STRING("C", id("C:11:0082059AD3BD;").c_str());
    TEST_ASSERT_EQUAL_STRING("EI-FW3", id("EI-FW3:1:ABC;").c_str());
    TEST_ASSERT_EQUAL_STRING("ToyS", id("ToyS:2:FF;").c_str());
    // No ':' keeps the first character, as before.
    TEST_ASSERT_EQUAL_STRING("W", id("W;").c_str());
    TEST_ASSERT_EQUAL_STRING("", id(":11:00;").c_str());
    TEST_ASSERT_EQUAL_STRING("", id("").c_str());
    TEST_ASSERT_EQUAL_STRING("", id("A B:1;").c_str());
    TEST_ASSERT_EQUAL_STRING("", id(";").c_str());
    TEST_ASSERT_EQUAL_STRING("", id("ABCDEFGHIJKLMNOPQ:1;").c_str());
    TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJKLMNOP", id("ABCDEFGHIJKLMNOP:1;").c_str());
    TEST_ASSERT_EQUAL_STRING("", identifierFromReply(nullptr, 4).c_str());
    const char withNul[] = {'C', '\0', ':', '1'};
    TEST_ASSERT_EQUAL_STRING("", identifierFromReply(withNul, sizeof(withNul)).c_str());
}

void test_lovense_replies_are_cut_to_a_fixed_size() {
    std::string big(600, 'Z');
    big[0] = 'C';
    big[1] = ':';
    const lovense::Reply reply = lovense::makeReply(
        reinterpret_cast<const uint8_t *>(big.data()), big.size());
    TEST_ASSERT_EQUAL(lovense::MAX_REPLY_LENGTH, reply.length);
    TEST_ASSERT_EQUAL_STRING(
        "C", lovense::identifierFromReply(reply.text, reply.length).c_str());
    const lovense::Reply empty = lovense::makeReply(nullptr, 20);
    TEST_ASSERT_EQUAL(0, empty.length);
    const uint8_t shortReply[] = {'P', ':', '1'};
    const lovense::Reply small = lovense::makeReply(shortReply, sizeof(shortReply));
    TEST_ASSERT_EQUAL(3, small.length);
    TEST_ASSERT_EQUAL_STRING(
        "P", lovense::identifierFromReply(small.text, small.length).c_str());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_wildcard_matching);
    RUN_TEST(test_other_characters_match_only_themselves);
    RUN_TEST(test_long_names_are_matched_quickly);
    RUN_TEST(test_name_patterns_the_registry_keeps);
    RUN_TEST(test_shipped_names_match_as_they_did_with_regular_expressions);
    RUN_TEST(test_only_the_lovense_protocol_is_driven);
    RUN_TEST(test_registered_services_are_the_lovense_services);
    RUN_TEST(test_driven_protocols_name_tx_and_rx_for_every_service);
    RUN_TEST(test_generic_services_are_listed_only_with_a_lovense_name);
    RUN_TEST(test_lovense_device_type_reply);
    RUN_TEST(test_lovense_replies_are_cut_to_a_fixed_size);
    return UNITY_END();
}
