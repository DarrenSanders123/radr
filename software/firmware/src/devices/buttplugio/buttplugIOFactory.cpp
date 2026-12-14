#include "buttplugIOFactory.h"

#include "../registry.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "utils.h"

namespace {

/// @brief Reads the BLE characteristics for a device from its protocol file.
///
/// The protocol file is parsed into PSRAM and released before this returns.
/// A device starts its connection task as soon as it is constructed, and
/// that task's stack must come from internal RAM, so no large document may
/// still be alive when the device is created.
///
/// @param configFileName The protocol file the registry holds for the service
/// @param serviceUUID The advertised service UUID the device was listed by
/// @param deviceName The advertised device name
/// @param characteristics Receives a copy of the service's characteristics
/// @return true if the file describes the device and its service
bool findConfiguration(const String& configFileName,
                       const std::string& serviceUUID,
                       const String& deviceName,
                       JsonDocument& characteristics) {
    JsonDocument configDoc(buttplugJsonAllocator());
    if (!readJsonFile(configFileName, configDoc)) {
        return false;
    }
    vTaskDelay(1);

    ESP_LOGI("BUTTPLUGIO", "Opened config file: %s", configFileName.c_str());

    if (!validateConfigStructure(configDoc, configFileName)) {
        return false;
    }
    vTaskDelay(1);

    // Listed by the same check at scan time; repeated against the file read
    // now.
    JsonObjectConst communication = configDoc["communication"][0];
    JsonObjectConst btleData = communication["btle"];
    JsonArrayConst names = btleData["names"];
    if (!matchesDeviceName(deviceName, names)) {
        return false;
    }
    vTaskDelay(1);

    JsonObjectConst found = extractCharacteristics(configDoc, serviceUUID);
    vTaskDelay(1);

    // The driver writes to "tx" and reads "rx".
    if (found.isNull() || !found["tx"].is<const char*>() ||
        !found["rx"].is<const char*>()) {
        return false;
    }

    characteristics.set(found);
    return true;
}

}  // namespace

/// @brief A device factory for devices that use the ButtplugIO protocol.
/// @param advertisedDevice The advertised BLE device to create a device for
/// @param service The advertised service UUID the device was listed by
/// @return A pointer to the created Device, or nullptr if creation failed
Device* ButtplugIODeviceFactory(const NimBLEAdvertisedDevice* advertisedDevice,
                                const NimBLEUUID& service) {
    String deviceName = String(advertisedDevice->getName().c_str());

    const char* protocolFile = getDeviceProtocolFile(service);
    if (protocolFile == nullptr) {
        ESP_LOGW("BUTTPLUGIO", "No protocol for service %s",
                 service.toString().c_str());
        return nullptr;
    }

    const String configFileName = protocolFile;
    JsonDocument characteristics;
    if (!findConfiguration(configFileName, service.toString(), deviceName,
                           characteristics)) {
        ESP_LOGW("BUTTPLUGIO",
                 "No matching configuration found for device: %s",
                 deviceName.c_str());
        return nullptr;
    }

    // Every driven protocol (drivenProtocols.h) is Lovense's.
    return new LovenseDevice(advertisedDevice, service, configFileName,
                             characteristics.as<JsonObjectConst>());
}
