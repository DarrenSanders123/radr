#ifndef REGISTRY_H
#define REGISTRY_H

#include <NimBLEUUID.h>

#include <string>

#include "device.h"

// Factory function type for creating device instances. `service` is the
// advertised service UUID the device was found by.
typedef Device *(*DeviceFactory)(
    const NimBLEAdvertisedDevice *advertisedDevice, const NimBLEUUID &service);

// Initialize the device registry (loads from LittleFS)
void initRegistry();

// The factory for a device that advertises `serviceUUID` under `name`, or
// nullptr. A service with its own device class (the OSSM) is found by its
// UUID; a Buttplug service only when the name also matches a name pattern of
// its protocol file. Runs on the BLE host task: no allocation beyond the
// UUID string, no file access.
const DeviceFactory *findDeviceFactory(const NimBLEUUID &serviceUUID,
                                       const std::string &name);

// The protocol file of a Buttplug service, or nullptr.
const char *getDeviceProtocolFile(const NimBLEUUID &serviceUUID);

// Number of registered services, and the upper-case UUID of one of them
// (nullptr when the index is out of range).
size_t getDeviceRegistrySize();
const char *getDeviceRegistryUuid(size_t index);

#endif
