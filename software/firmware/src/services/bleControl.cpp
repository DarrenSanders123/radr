#include "bleControl.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>

#include "ble_control_consent.h"
#include "lastInteraction.h"
#include "remote_raise_limit.h"
#include "state/remote.h"

namespace {

constexpr const char *kLogTag = "BLE_CONTROL";

constexpr const char *kPressAllow =
    "Press Allow on the RADR to let this app control it";
constexpr const char *kOpenMenu =
    "Wake the RADR and open its main menu; it will then ask whether to allow "
    "Bluetooth control";
constexpr const char *kTryLater =
    "The RADR did not allow Bluetooth control; try again in half a minute";
constexpr const char *kNoLease = "Acquire a control lease first";

// The gate is used from the RAD BLE server task, the NimBLE host task (a
// client disconnecting ends its lease), the button task and the timer task.
portMUX_TYPE gateLock = portMUX_INITIALIZER_UNLOCKED;
ble_consent::Gate gate;
raise_limit::Limiter limiters[static_cast<size_t>(BleRaiseControl::Count)];
TimerHandle_t promptTimer = nullptr;

struct Locked {
    Locked() { taskENTER_CRITICAL(&gateLock); }
    ~Locked() { taskEXIT_CRITICAL(&gateLock); }
};

void postPromptClosed(void *, uint32_t) {
    if (stateMachine != nullptr)
        stateMachine->process_event(ble_consent_closed{});
}

void onPromptTimeout(TimerHandle_t self) {
    bool current = false;
    {
        Locked lock;
        current = promptTimer == self;
        if (current) promptTimer = nullptr;
    }
    xTimerDelete(self, 0);
    if (current && stateMachine != nullptr)
        stateMachine->process_event(ble_consent_closed{});
}

BleConsentAnswer refuse(const char *code, const char *message) {
    return {false, code, message};
}

}  // namespace

BleConsentAnswer checkBleControlConsent(const char *operation,
                                        uint32_t lease) {
    if (ble_consent::isReadOnlyOperation(operation)) return {true, "", ""};
    const uint32_t now = millis();
    ble_consent::Check check;
    {
        Locked lock;
        check = gate.check(lease, now);
    }
    switch (check) {
        case ble_consent::Check::Allowed:
            return {true, "", ""};
        case ble_consent::Check::Waiting:
            return refuse("consent_required", kPressAllow);
        case ble_consent::Check::Quiet:
            return refuse("consent_required", kTryLater);
        case ble_consent::Check::NoLease:
            return refuse("lease_required", kNoLease);
        case ble_consent::Check::Ask:
            break;
    }
    // Never on a dimmed or sleeping screen: the press that wakes it would
    // answer a prompt nobody has read.
    if (stateMachine == nullptr || idleState != IdleState::NOT_IDLE)
        return refuse("consent_required", kOpenMenu);
    bool opened = false;
    {
        Locked lock;
        opened = gate.open(lease, now);
    }
    if (!opened) return refuse("consent_required", kTryLater);
    // Only the main menu, settings and the device list take this event, so
    // the prompt never covers a session or a job in progress.
    if (!stateMachine->process_event(ble_consent_requested{})) {
        Locked lock;
        gate.withdraw(lease);
        return refuse("consent_required", kOpenMenu);
    }
    ESP_LOGI(kLogTag, "asking whether to allow Bluetooth control");
    return refuse("consent_required", kPressAllow);
}

bool bleControlApproved() {
    Locked lock;
    return gate.approved();
}

void onBleControlLeaseEnded() {
    bool wasPrompting = false;
    bool wasApproved = false;
    {
        Locked lock;
        wasPrompting = gate.prompting();
        wasApproved = gate.approved();
        gate.leaseEnded(millis());
    }
    if (wasApproved) ESP_LOGI(kLogTag, "Bluetooth control ended with its lease");
    // May run on the NimBLE host task: leave the prompt from the timer task.
    if (wasPrompting)
        xTimerPendFunctionCall(postPromptClosed, nullptr, 0,
                               pdMS_TO_TICKS(10));
}

int limitBleRaise(BleRaiseControl control, int current, int requested,
                  bool &limited) {
    const size_t index = static_cast<size_t>(control);
    if (index >= static_cast<size_t>(BleRaiseControl::Count)) {
        limited = requested > current;
        return requested > current ? current : requested;
    }
    raise_limit::Step step{};
    {
        Locked lock;
        step = limiters[index].apply(current, requested, millis());
    }
    limited = step.limited;
    return step.value;
}

bool bleConsentPromptArmed() {
    Locked lock;
    return gate.armed(millis());
}

void allowBleControlFromPrompt() {
    bool approved = false;
    {
        Locked lock;
        const uint32_t now = millis();
        approved = gate.approve(now);
        // Too late: the prompt leaves the screen as refused.
        if (!approved) gate.close(now);
    }
    ESP_LOGI(kLogTag, "%s", approved ? "Bluetooth control allowed on the RADR"
                                 : "Allow pressed after the prompt closed");
}

void declineBleControlFromPrompt() {
    Locked lock;
    gate.close(millis());
}

void startBleConsentTimeout() {
    cancelBleConsentTimeout();
    TimerHandle_t timer =
        xTimerCreate("bleConsent", pdMS_TO_TICKS(ble_consent::kPromptMs),
                     pdFALSE, nullptr, onPromptTimeout);
    // Without a timer the prompt stays until a button answers it; the gate
    // still refuses to approve it once kPromptMs has passed.
    if (timer == nullptr) return;
    {
        Locked lock;
        promptTimer = timer;
    }
    xTimerStart(timer, 0);
}

void cancelBleConsentTimeout() {
    TimerHandle_t timer = nullptr;
    {
        Locked lock;
        timer = promptTimer;
        promptTimer = nullptr;
    }
    if (timer != nullptr) xTimerDelete(timer, 0);
}
