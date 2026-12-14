#include "blePairing.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>

#include "services/rad_ble.h"
#include "state/remote.h"

#if defined(RADBLE_LOG_PASSKEY) && !defined(VERSIONDEV)
#error "RADBLE_LOG_PASSKEY prints pairing codes: development bench builds only"
#endif
#if defined(RADR_BLE_PAIRING_BENCH_HOOK) && !defined(VERSIONDEV)
#error "RADR_BLE_PAIRING_BENCH_HOOK opens pairing over serial: development bench builds only"
#endif

namespace {

constexpr const char *kLogTag = "BLE_PAIRING";

// Written on the NimBLE host task, read by the drawing task and the state
// machine.
portMUX_TYPE trackerLock = portMUX_INITIALIZER_UNLOCKED;
ble_pairing::Tracker tracker;

struct Locked {
    Locked() { taskENTER_CRITICAL(&trackerLock); }
    ~Locked() { taskEXIT_CRITICAL(&trackerLock); }
};

void postPairingChanged(void *, uint32_t) {
    if (stateMachine != nullptr)
        stateMachine->process_event(ble_pairing_changed{});
}

// The host task must not run state machine actions (drawing, LEDs): the
// timer task does, as for the Bluetooth control prompt.
void redrawLater() {
    if (xTimerPendFunctionCall(postPairingChanged, nullptr, 0, 0) != pdPASS)
        ESP_LOGW(kLogTag, "Could not queue the pairing page redraw");
}

}  // namespace

void onBlePasskeyShown(uint32_t passkey, void *) {
    {
        Locked lock;
        tracker.passkeyShown(passkey);
    }
    redrawLater();
}

void onBlePairingFinished(bool paired, void *) {
    {
        Locked lock;
        tracker.finished(paired);
    }
    // Runs on the NimBLE host task (5 KB stack): its headroom after the
    // pairing math is the number to watch.
    ESP_LOGI(kLogTag,
             "Pairing %s; host stack headroom %u B, internal RAM free %u B, "
             "largest %u B",
             paired ? "succeeded" : "failed",
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(
                 heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
    redrawLater();
}

void onBlePairingWindowChanged(bool open, void *) {
    {
        Locked lock;
        if (open)
            tracker.windowOpened();
        else
            tracker.windowClosed();
    }
    redrawLater();
}

bool openBlePairingWindow() {
    // The window callback also reports this; set it here so the page never
    // shows "closed" while the window opens.
    {
        Locked lock;
        tracker.windowOpened();
    }
    if (radBleServer.openPairingWindow()) return true;
    {
        Locked lock;
        tracker.windowClosed();
    }
    ESP_LOGW(kLogTag, "The pairing window did not open");
    return false;
}

void closeBlePairingWindow() { radBleServer.closePairingWindow(); }

ble_pairing::View blePairingView() {
    Locked lock;
    return tracker.view();
}

bool forgetBleDevices() {
    // NimBLE removes no bond while the device scans (the server pauses its
    // own advertising around the removal).
    NimBLEScan *scan = NimBLEDevice::getScan();
    if (scan != nullptr && scan->isScanning()) scan->stop();
    const bool removed = radBleServer.forgetAllPairings();
    ESP_LOGI(kLogTag, "Forget Bluetooth devices: %s, %d left",
             removed ? "ok" : "failed", radBleServer.pairingCount());
    return removed;
}

namespace {

// A stored subscription of a device that is not connected right now: it is
// written back when that device subscribes again after reconnecting.
struct StaleSubscription {
    bool found = false;
    ble_store_key_cccd key{};
};

int findStaleSubscription(int objType, ble_store_value *value,
                          void *cookie) {
    if (objType != BLE_STORE_OBJ_TYPE_CCCD) return 0;
    auto *stale = static_cast<StaleSubscription *>(cookie);
    ble_gap_conn_desc connection;
    if (ble_gap_conn_find_by_addr(&value->cccd.peer_addr, &connection) == 0)
        return 0;  // that device is connected: keep its subscription
    ble_store_key_from_value_cccd(&stale->key, &value->cccd);
    stale->found = true;
    return 1;  // stop
}

class StoreGuard final : public NimBLEDeviceCallbacks {
    int onStoreStatus(ble_store_status_event *event, void *arg) override {
        // NimBLE's default makes room for a subscription by unpairing
        // another device. Drop a subscription of a device that is not
        // connected instead (it subscribes again when it reconnects); with
        // none, the new subscription is not stored. A new pairing with the
        // store full still replaces the oldest one.
        if (event != nullptr && event->event_code == BLE_STORE_EVENT_OVERFLOW &&
            (event->overflow.obj_type == BLE_STORE_OBJ_TYPE_CCCD ||
             event->overflow.obj_type == BLE_STORE_OBJ_TYPE_CSFC)) {
            if (event->overflow.obj_type == BLE_STORE_OBJ_TYPE_CCCD) {
                StaleSubscription stale;
                ble_store_iterate(BLE_STORE_OBJ_TYPE_CCCD,
                                  findStaleSubscription, &stale);
                if (stale.found && ble_store_delete_cccd(&stale.key) == 0)
                    return 0;  // room made: NimBLE writes again
            }
            ESP_LOGW(kLogTag, "Subscription store full; keeping every pairing");
            return BLE_HS_ESTORE_CAP;
        }
        return ble_store_util_status_rr(event, arg);
    }
} storeGuard;

}  // namespace

void installBleStoreGuard() { NimBLEDevice::setDeviceCallbacks(&storeGuard); }
