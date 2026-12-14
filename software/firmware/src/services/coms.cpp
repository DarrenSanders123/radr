#include "coms.h"

/** NimBLE_Client Demo:
 *
 *  Demonstrates many of the available features of the NimBLE client library.
 *
 *  Created: on March 24 2020
 *      Author: H2zero
 */

#include <Arduino.h>

#include <NimBLEDevice.h>
#include <esp_log.h>

#include "blePairing.h"
#include "rad_ble.h"
#include "utils/psramTask.h"

static const char *TAG_COMS = "COMS";

// More than fit on the device list; bounds the memory a crowded room costs.
static constexpr size_t kMaxDiscoveredDevices = 16;

static std::string lastAddress;
std::string lastConnectedAddress() { return lastAddress; }

// Written by the BLE host task (scan results) and read by the UI and the
// state machine; every access holds discoveredDevicesLock.
static std::vector<DiscoveredDevice> discoveredDevices;
namespace {
SemaphoreHandle_t discoveredDevicesLock() {
    static SemaphoreHandle_t lock = xSemaphoreCreateMutex();
    return lock;
}

struct DiscoveredDevicesGuard {
    DiscoveredDevicesGuard() { xSemaphoreTake(discoveredDevicesLock(), portMAX_DELAY); }
    ~DiscoveredDevicesGuard() { xSemaphoreGive(discoveredDevicesLock()); }
    DiscoveredDevicesGuard(const DiscoveredDevicesGuard &) = delete;
    DiscoveredDevicesGuard &operator=(const DiscoveredDevicesGuard &) = delete;
};
}  // namespace

struct ScanMonitorRequest {
    int timeoutMs;
    void (*callback)();
    uint32_t generation;
};

static volatile uint32_t scanGeneration = 0;

class PeripheralCallbacks final : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *, NimBLEConnInfo &connection) override {
        radBleServer.onConnect(connection.getConnHandle());
    }

    void onDisconnect(NimBLEServer *server, NimBLEConnInfo &connection,
                      int) override {
        radBleServer.onDisconnect(connection.getConnHandle());
        server->startAdvertising();
    }

    // Passkey pairing (services/blePairing.h): the RAD BLE server supplies a
    // fresh code for each pairing and decides which pairings to keep.
    uint32_t onPassKeyDisplay() override {
        return radBleServer.onPassKeyDisplay();
    }

    void onConfirmPassKey(NimBLEConnInfo &connection, uint32_t passkey) override {
        radBleServer.onConfirmPassKey(connection, passkey);
    }

    void onAuthenticationComplete(NimBLEConnInfo &connection) override {
        radBleServer.onAuthenticationComplete(connection);
    }
} peripheralCallbacks;

/** Define a class to handle the callbacks when scan events are received */
class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice *advertisedDevice) override {
        // get all service UUIDs
        const DeviceFactory *factory = nullptr;
        NimBLEUUID matchedService;
        auto countOfServiceUUIDs = advertisedDevice->getServiceUUIDCount();
        // No yield in here: this runs on the BLE host task with a pointer
        // into NimBLE's scan results, and the less time it holds it the
        // better. Other people's devices are not logged: only a supported
        // one is, by its service and without its name.
        const std::string name = advertisedDevice->getName();
        for (int i = 0; i < countOfServiceUUIDs; i++) {
            const NimBLEUUID serviceUUID = advertisedDevice->getServiceUUID(i);

            // check if the service UUID is in the registry; a Buttplug
            // service also needs a name its protocol knows
            factory = findDeviceFactory(serviceUUID, name);

            if (factory != nullptr) {
                matchedService = serviceUUID;
                break;
            }
        }

        if (!factory) {
            return;
        }

        // Check if device already exists in list (by address)
        const NimBLEAddress address = advertisedDevice->getAddress();
        DiscoveredDevicesGuard guard;
        for (auto &dev : discoveredDevices) {
            if (dev.advertisement.getAddress() == address) {
                // Update RSSI if device already in list
                dev.rssi = advertisedDevice->getRSSI();
                return;
            }
        }
        if (discoveredDevices.size() >= kMaxDiscoveredDevices) return;

        // Add new device to list
        DiscoveredDevice newDevice;
        newDevice.advertisement = *advertisedDevice;
        newDevice.factory = factory;
        newDevice.service = matchedService;
        newDevice.name = advertisedDevice->getName().c_str();
        newDevice.rssi = advertisedDevice->getRSSI();
        ESP_LOGI(TAG_COMS, "Found a supported device: service %s (RSSI: %d)",
                 matchedService.toString().c_str(), newDevice.rssi);
        discoveredDevices.push_back(std::move(newDevice));

        return;
    }

    void onScanEnd(const NimBLEScanResults &results, int reason) override {
        ESP_LOGI(TAG_COMS, "Scan ended. Found %d devices",
                 discoveredDevices.size());
    }
} scanCallbacks;

/** Notification / Indication receiving handler callback */
void notifyCB(NimBLERemoteCharacteristic *pRemoteCharacteristic, uint8_t *pData,
              size_t length, bool isNotify) {
    std::string str = (isNotify == true) ? "Notification" : "Indication";
    str += " from ";
    str += pRemoteCharacteristic->getClient()->getPeerAddress().toString();
    str += ": Service = " +
           pRemoteCharacteristic->getRemoteService()->getUUID().toString();
    str += ", Characteristic = " + pRemoteCharacteristic->getUUID().toString();
    str += ", Value = " + std::string((char *)pData, length);

    ESP_LOGV(TAG_COMS, "%s", str.c_str());
}

void initBLE() {
    ESP_LOGI(TAG_COMS, "Starting NimBLE Client");

    /** Initialize NimBLE and set the device name */
    static String deviceName = radble::loadDeviceName("RADR");
    installBleStoreGuard();
    NimBLEDevice::init(deviceName.c_str());
    NimBLEDevice::setMTU(512);

    /** Set the transmit power to maximum (9 dBm for ESP32) */
    NimBLEDevice::setPower(9); /** 9dBm */
    NimBLEScan *pScan = NimBLEDevice::getScan();

    /** Set the callbacks to call when scan events occur, no duplicates */
    pScan->setScanCallbacks(&scanCallbacks, false);
    // NimBLE keeps its default result storage. With setMaxResults(0) its
    // stop() frees every stored advertisement on the calling task, and
    // stop() runs on several tasks while the BLE host task may still be in
    // onResult with one of them. The results are freed when the next scan
    // starts (no scan running then); the device list holds its own copies.
    // Report a scannable device only once its scan response arrives, as
    // before NimBLE-Arduino 2.5. Its timed report of devices still waiting
    // for one reads the waiting list on the BLE host task while stop() clears
    // it on ours; with the timeout off that timer never runs.
    pScan->setScanResponseTimeout(0);

    /** Set scan interval (how often) and window (how long) in milliseconds */
    pScan->setInterval(100);
    pScan->setWindow(100);

    /**
     * Active scan will gather scan response data from advertisers
     *  but will use more energy from both devices
     */
    pScan->setActiveScan(true);

    NimBLEServer *server = NimBLEDevice::createServer();
    // Static object: NimBLE must not delete it on deinit(true).
    server->setCallbacks(&peripheralCallbacks, false);
    if (initRadBle(server)) {
        NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
        advertising->setName(deviceName.c_str());
        advertising->addServiceUUID(radBleServer.serviceUuid());
        advertising->enableScanResponse(true);
        advertising->start();
        ESP_LOGI(TAG_COMS, "RAD BLE peripheral advertising started");
    } else {
        ESP_LOGE(TAG_COMS, "RAD BLE peripheral initialization failed");
    }

    /** Start scanning for advertisers */
    // pScan->start(scanTimeMs);
    ESP_LOGI(TAG_COMS, "Scanning for peripherals");
}

std::vector<DiscoveredDevice> getDiscoveredDevices() {
    DiscoveredDevicesGuard guard;
    return discoveredDevices;
}

size_t getDiscoveredDeviceCount() {
    DiscoveredDevicesGuard guard;
    return discoveredDevices.size();
}

void clearDiscoveredDevices() {
    DiscoveredDevicesGuard guard;
    discoveredDevices.clear();
    discoveredDevices.shrink_to_fit();
    ESP_LOGI(TAG_COMS, "Cleared discovered devices list");
}

void connectToDiscoveredDevice(int index) {
    DiscoveredDevice selected;
    {
        DiscoveredDevicesGuard guard;
        if (index < 0 || index >= (int)discoveredDevices.size()) {
            ESP_LOGE(TAG_COMS, "Invalid device index: %d", index);
            fireStateMachineConnectedErrorEvent();
            return;
        }
        selected = discoveredDevices[index];
    }
    ESP_LOGI(TAG_COMS, "Connecting to device: %s", selected.name.c_str());

    // Stop scanning
    NimBLEDevice::getScan()->stop();

    // A device left over from an earlier attempt must not leak or keep its
    // client callbacks.
    if (device != nullptr) {
        Device *leftover = device;
        device = nullptr;
        Device::destroy(leftover);
    }

    lastAddress = selected.advertisement.getAddress().toString();

    // Create device instance; it copies the advertisement.
    Device *created =
        (*selected.factory)(&selected.advertisement, selected.service);
    if (created == nullptr) {
        updateStatusText("This device is not supported.");
        fireStateMachineConnectedErrorEvent();
        return;
    }
    device = created;
    if (!created->startConnection()) {
        // The connected_error_event transition destroys the device.
        fireStateMachineConnectedErrorEvent();
    }
}

bool startScanWithTimeout(int timeoutMs, void (*onComplete)()) {
    clearDiscoveredDevices();
    NimBLEScan *pScan = NimBLEDevice::getScan();
    const uint32_t generation = ++scanGeneration;
    if (pScan->isScanning()) pScan->stop();
    if (!pScan->start(0)) {
        ESP_LOGE(TAG_COMS, "Could not start BLE scan");
        return false;
    }

    // Start a task to monitor scanning and call callback
    // NOTE: Stack size must be large enough to handle the callback chain,
    // which includes state machine processing and UI operations
    auto *request = new ScanMonitorRequest{timeoutMs, onComplete, generation};
    if (createInternalTask(
        [](void *param) {
            auto *request = static_cast<ScanMonitorRequest *>(param);

            // Wait for scan timeout
            vTaskDelay(pdMS_TO_TICKS(request->timeoutMs));

            // A newer request owns the scanner and its completion callback.
            if (request->generation != scanGeneration) {
                delete request;
                vTaskDelete(NULL);
                return;
            }

            // Stop scanning
            NimBLEScan *pScan = NimBLEDevice::getScan();
            if (pScan->isScanning()) {
                pScan->stop();
            }

            // Call completion callback
            if (request->callback) {
                request->callback();
            }

            delete request;
            vTaskDelete(NULL);
        },
        "scanMonitor", 8192, request, 1, nullptr, tskNO_AFFINITY) != pdPASS) {
        delete request;
        ++scanGeneration;
        pScan->stop();
        ESP_LOGE(TAG_COMS, "Could not create BLE scan monitor task");
        return false;
    }
    return true;
}
