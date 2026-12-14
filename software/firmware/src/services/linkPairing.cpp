#include "linkPairing.h"

#include <esp_log.h>
#include <freertos/FreeRTOS.h>

// Defined in remote.cpp; deferred to the timer task, because the request
// comes from NimBLE's host task.
void fireStateMachinePasskeyRequestedEvent();

namespace linkPairing {
namespace {

const char *TAG = "LINK_PAIRING";

portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
bool active = false;
bool codeRequested = false;
bool answered = false;
uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;

}  // namespace

void begin() {
    portENTER_CRITICAL(&lock);
    active = true;
    codeRequested = false;
    answered = false;
    connHandle = BLE_HS_CONN_HANDLE_NONE;
    portEXIT_CRITICAL(&lock);
}

bool end() {
    portENTER_CRITICAL(&lock);
    const bool requested = codeRequested;
    active = false;
    codeRequested = false;
    answered = false;
    connHandle = BLE_HS_CONN_HANDLE_NONE;
    portEXIT_CRITICAL(&lock);
    return requested;
}

void requestCode(const NimBLEConnInfo &connInfo) {
    portENTER_CRITICAL(&lock);
    const bool accept = active && !codeRequested;
    if (accept) {
        codeRequested = true;
        answered = false;
        connHandle = connInfo.getConnHandle();
    }
    portEXIT_CRITICAL(&lock);
    if (!accept) {
        ESP_LOGW(TAG, "Code request on conn %u ignored: no pairing is running",
                 connInfo.getConnHandle());
        return;
    }
    ESP_LOGI(TAG, "Peripheral shows a code; asking for it");
    fireStateMachinePasskeyRequestedEvent();
}

bool submitCode(uint32_t code) {
    portENTER_CRITICAL(&lock);
    const bool waiting = active && codeRequested && !answered;
    const uint16_t handle = connHandle;
    if (waiting) answered = true;
    portEXIT_CRITICAL(&lock);
    if (!waiting) return false;

    NimBLEClient *client = NimBLEDevice::getClientByHandle(handle);
    if (client == nullptr) {
        ESP_LOGW(TAG, "The link that asked for a code is gone");
        return false;
    }
    // The code itself is never logged.
    const bool sent = NimBLEDevice::injectPassKey(client->getConnInfo(), code);
    ESP_LOGI(TAG, "Code %s", sent ? "sent" : "could not be sent");
    return sent;
}

}  // namespace linkPairing
