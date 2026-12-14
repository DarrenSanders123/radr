#include "registry.h"
#include <Arduino.h>

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <string>

#include "buttplugio/buttplugIOFactory.h"
#include "buttplugio/drivenProtocols.h"
#include "buttplugio/nameMatch.h"
#include "buttplugio/utils.h"
#include "lovense/LovenseDevice.hpp"
#include "lovense/data.hpp"
#include "lovense/domi/domi_device.hpp"
#include "researchAndDesire/ossm/ossm_device.hpp"
#include "serviceUUIDs.h"

static const char *REGISTRY_TAG = "REGISTRY";

// The registry is one table instead of a map. A map of 92 UUID strings took
// about 10 KB of internal RAM in roughly 180 small blocks, which RADR cannot
// spare: once Wi-Fi and BLE are up, internal RAM decides whether the BLE
// connection task can be created at all. The table is a single block that
// lives in PSRAM (internal RAM only when the board has no PSRAM).
//
// Only Buttplug services of a protocol the remote drives are registered
// (buttplug::DRIVEN_PROTOCOL_FILES), each with that protocol, and a device is
// listed only when its advertised name matches one of the protocol's name
// patterns: many of those services are generic (Nordic UART, 0xFFF0) and
// used by products of every kind.
namespace {
constexpr size_t kUuidLength = 36;
constexpr int8_t kNoProtocol = -1;

struct RegistryEntry {
    char uuid[kUuidLength + 1];  // upper case
    DeviceFactory factory;
    int8_t protocol;  // index into DRIVEN_PROTOCOL_FILES, kNoProtocol for none
};

RegistryEntry *entries = nullptr;
size_t entryCount = 0;
size_t entryCapacity = 0;

// The name patterns of each driven protocol, packed one after the other
// with their terminators, in one PSRAM block.
struct ProtocolNames {
    char *patterns = nullptr;
    size_t count = 0;
};
ProtocolNames protocolNames[buttplug::DRIVEN_PROTOCOL_COUNT];
constexpr size_t kMaxNamePatterns = 64;

Device *createOssm(const NimBLEAdvertisedDevice *advertisedDevice,
                   const NimBLEUUID &) {
    return new OSSM(advertisedDevice);
}

// Services with their own device class. They are added before registry.json,
// so a file entry can never replace them.
struct ExplicitService {
    const char *uuid;
    DeviceFactory factory;
};
const ExplicitService kExplicitServices[] = {
    {OSSM_SERVICE_ID, createOssm},
};

const RegistryEntry *findEntry(const char *upperCaseUuid) {
    for (size_t i = 0; i < entryCount; i++) {
        if (strcmp(upperCaseUuid, entries[i].uuid) == 0) {
            return &entries[i];
        }
    }
    return nullptr;
}

const RegistryEntry *findEntry(const NimBLEUUID &serviceUUID) {
    // Registry keys are the upper-case form of NimBLEUUID::toString().
    std::string uuidStr = serviceUUID.toString();
    std::transform(uuidStr.begin(), uuidStr.end(), uuidStr.begin(), ::toupper);
    return findEntry(uuidStr.c_str());
}

// The first entry for a UUID wins, as it did with the map.
void addEntry(const char *uuid, DeviceFactory factory, int8_t protocol) {
    const size_t length = strlen(uuid);
    if (entryCount >= entryCapacity || length == 0 || length > kUuidLength) {
        ESP_LOGW(REGISTRY_TAG, "Skipped registry entry: %s", uuid);
        return;
    }
    RegistryEntry &entry = entries[entryCount];
    for (size_t i = 0; i < length; i++) {
        entry.uuid[i] = static_cast<char>(toupper(uuid[i]));
    }
    entry.uuid[length] = '\0';
    if (findEntry(entry.uuid) != nullptr) return;
    entry.factory = factory;
    entry.protocol = protocol;
    entryCount++;
}

// Reads the name patterns of a driven protocol file. Without them no device
// of that protocol is listed.
void loadProtocolNames(size_t protocol) {
    const char *file = buttplug::DRIVEN_PROTOCOL_FILES[protocol];
    JsonDocument filter;
    filter["communication"][0]["btle"]["names"] = true;
    JsonDocument doc(buttplugJsonAllocator());
    File source = LittleFS.open(file, "r");
    if (!source) {
        ESP_LOGW(REGISTRY_TAG, "Failed to open %s", file);
        return;
    }
    const DeserializationError error =
        deserializeJson(doc, source, DeserializationOption::Filter(filter));
    source.close();
    if (error) {
        ESP_LOGW(REGISTRY_TAG, "Failed to parse %s: %s", file, error.c_str());
        return;
    }

    JsonArrayConst names = doc["communication"][0]["btle"]["names"];
    size_t bytes = 0;
    size_t count = 0;
    for (JsonVariantConst name : names) {
        if (count == kMaxNamePatterns) break;
        if (!name.is<const char *>() ||
            !buttplug::isNamePattern(name.as<const char *>()))
            continue;
        bytes += strlen(name.as<const char *>()) + 1;
        count++;
    }
    if (count == 0) return;

    char *patterns = static_cast<char *>(heap_caps_malloc_prefer(
        bytes, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT));
    if (patterns == nullptr) {
        ESP_LOGE(REGISTRY_TAG, "No memory for the names of %s", file);
        return;
    }
    char *next = patterns;
    size_t copied = 0;
    for (JsonVariantConst name : names) {
        if (copied == count) break;
        if (!name.is<const char *>() ||
            !buttplug::isNamePattern(name.as<const char *>()))
            continue;
        const size_t length = strlen(name.as<const char *>()) + 1;
        memcpy(next, name.as<const char *>(), length);
        next += length;
        copied++;
    }
    protocolNames[protocol].patterns = patterns;
    protocolNames[protocol].count = count;
    ESP_LOGI(REGISTRY_TAG, "%s: %u name patterns", file,
             static_cast<unsigned>(count));
}

bool nameMatchesProtocol(int8_t protocol, const char *name) {
    if (protocol < 0 ||
        static_cast<size_t>(protocol) >= buttplug::DRIVEN_PROTOCOL_COUNT)
        return false;
    const ProtocolNames &names = protocolNames[protocol];
    const char *pattern = names.patterns;
    for (size_t i = 0; i < names.count; i++) {
        if (buttplug::matchesNamePattern(pattern, name)) return true;
        pattern += strlen(pattern) + 1;
    }
    return false;
}

bool allocateEntries(size_t capacity) {
    heap_caps_free(entries);
    entryCount = 0;
    entryCapacity = 0;
    entries = static_cast<RegistryEntry *>(heap_caps_malloc_prefer(
        capacity * sizeof(RegistryEntry), 2,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_DEFAULT));
    if (entries == nullptr) {
        ESP_LOGE(REGISTRY_TAG, "No memory for %u registry entries",
                 static_cast<unsigned>(capacity));
        return false;
    }
    entryCapacity = capacity;
    return true;
}
}  // namespace

void initRegistry() {
    // Large and short-lived: keep the parsed file out of internal RAM too.
    JsonDocument doc(buttplugJsonAllocator());
    bool loaded = false;

    if (LittleFS.exists("/registry.json")) {
        ESP_LOGI(REGISTRY_TAG, "registry.json exists");
        File file = LittleFS.open("/registry.json", "r");
        if (file) {
            DeserializationError error = deserializeJson(doc, file);
            file.close();
            if (error) {
                ESP_LOGW(REGISTRY_TAG, "Failed to parse registry.json: %s",
                         error.c_str());
            } else {
                loaded = true;
                ESP_LOGI(REGISTRY_TAG, "Loaded device registry from LittleFS");
            }
        } else {
            ESP_LOGW(REGISTRY_TAG, "Failed to open registry.json");
        }
    } else {
        ESP_LOGD(REGISTRY_TAG, "registry.json not found in LittleFS");
    }

    JsonObjectConst services = doc.as<JsonObjectConst>();
    const size_t explicitCount =
        sizeof(kExplicitServices) / sizeof(kExplicitServices[0]);
    size_t drivenCount = 0;
    if (loaded) {
        for (JsonPairConst pair : services) {
            if (buttplug::drivenProtocolFor(pair.value().as<JsonArrayConst>()) >= 0)
                drivenCount++;
        }
    }
    if (!allocateEntries(explicitCount + drivenCount)) {
        return;
    }

    for (const ExplicitService &service : kExplicitServices) {
        addEntry(service.uuid, service.factory, kNoProtocol);
    }

    bool protocolUsed[buttplug::DRIVEN_PROTOCOL_COUNT] = {};
    if (loaded) {
        for (JsonPairConst pair : services) {
            const int protocol =
                buttplug::drivenProtocolFor(pair.value().as<JsonArrayConst>());
            if (protocol < 0) {
                ESP_LOGD(REGISTRY_TAG, "UUID %s: no driven protocol",
                         pair.key().c_str());
                continue;
            }
            addEntry(pair.key().c_str(), ButtplugIODeviceFactory,
                     static_cast<int8_t>(protocol));
            protocolUsed[protocol] = true;
        }
    }
    for (size_t protocol = 0; protocol < buttplug::DRIVEN_PROTOCOL_COUNT;
         protocol++) {
        heap_caps_free(protocolNames[protocol].patterns);
        protocolNames[protocol] = ProtocolNames{};
        if (protocolUsed[protocol]) loadProtocolNames(protocol);
    }
    ESP_LOGI(REGISTRY_TAG, "Device registry holds %u services",
             static_cast<unsigned>(entryCount));
}

const DeviceFactory *findDeviceFactory(const NimBLEUUID &serviceUUID,
                                       const std::string &name) {
    const RegistryEntry *entry = findEntry(serviceUUID);
    if (entry == nullptr) return nullptr;
    if (entry->protocol == kNoProtocol) return &entry->factory;
    if (nameMatchesProtocol(entry->protocol, name.c_str()))
        return &entry->factory;
    return nullptr;
}

const char *getDeviceProtocolFile(const NimBLEUUID &serviceUUID) {
    const RegistryEntry *entry = findEntry(serviceUUID);
    if (entry == nullptr || entry->protocol < 0 ||
        static_cast<size_t>(entry->protocol) >= buttplug::DRIVEN_PROTOCOL_COUNT)
        return nullptr;
    return buttplug::DRIVEN_PROTOCOL_FILES[entry->protocol];
}

size_t getDeviceRegistrySize() { return entryCount; }

const char *getDeviceRegistryUuid(size_t index) {
    return index < entryCount ? entries[index].uuid : nullptr;
}
