#ifndef BUTTPLUGIO_DEVICE_H
#define BUTTPLUGIO_DEVICE_H

#include <Arduino.h>

#include <LittleFS.h>

#include "../device.h"
#include "../lovense/LovenseDevice.hpp"

/// @brief A device factory for devices that use the ButtplugIO protocol.
/// @param advertisedDevice The advertised BLE device to create a device for
/// @param service The advertised service UUID the device was listed by
/// @return A pointer to the created Device, or nullptr if creation failed
Device* ButtplugIODeviceFactory(const NimBLEAdvertisedDevice* advertisedDevice,
                                const NimBLEUUID& service);

#endif  // BUTTPLUGIO_DEVICE_H
