#pragma once

#include <cstdint>
#include <cstring>

// Whether a Bluetooth app may control the remote. Holding the RAD BLE control
// lease is not enough: a person approves the lease on the RADR's own screen
// first, and the approval ends with that lease. Pure logic without Arduino
// types, tested natively (test/test_ble_control_guard); the device glue is
// src/services/bleControl.cpp.
namespace ble_consent {

// Presses in the prompt's first second are ignored, so a press meant for the
// menu underneath it cannot answer it.
constexpr uint32_t kArmMs = 1000;
// An unanswered prompt closes as a refusal after this long. It is shorter
// than the 30 s idle timeout, so the prompt never outlives the awake screen
// it was opened on.
constexpr uint32_t kPromptMs = 20000;
// After a refusal, or a prompt that timed out or lost its lease, no app can
// open another prompt for this long.
constexpr uint32_t kQuietMs = 30000;

enum class Check : uint8_t {
    Allowed,  // this lease was approved on the RADR
    Ask,      // not approved, and a prompt may be opened for it
    Waiting,  // the prompt on screen is for this lease
    Quiet,    // a prompt is open for another lease, or one was just refused
    NoLease,  // the request carries no lease
};

// Operations that only read. Mirrors Server::operationIsReadOnly in rad-ble:
// the library checks no lease for these, so they never need approval either.
inline bool isReadOnlyOperation(const char *operation) {
    if (operation == nullptr) return false;
    const size_t length = strlen(operation);
    constexpr const char kRead[] = ".read";
    constexpr size_t kReadLength = sizeof(kRead) - 1;
    if (length >= kReadLength &&
        strcmp(operation + length - kReadLength, kRead) == 0)
        return true;
    return strcmp(operation, "sensor.readMany") == 0 ||
           strcmp(operation, "output.read") == 0 ||
           strcmp(operation, "wifi.status") == 0 ||
           strcmp(operation, "ota.capabilities") == 0;
}

// Not thread safe: the device glue holds a lock around every call.
// Times are millis() values; differences are unsigned, so wraparound is fine.
class Gate {
   public:
    Check check(uint32_t lease, uint32_t now) {
        if (lease == 0) return Check::NoLease;
        if (approved_ != 0 && lease == approved_) return Check::Allowed;
        if (pending_ != 0) {
            if (now - openedAt_ < kPromptMs)
                return lease == pending_ ? Check::Waiting : Check::Quiet;
            // The screen's timer should have closed it already.
            close(now);
        }
        if (closed_ && now - closedAt_ < kQuietMs) return Check::Quiet;
        return Check::Ask;
    }

    // A prompt for `lease` goes on screen at `now`. False when check() would
    // not have answered Ask.
    bool open(uint32_t lease, uint32_t now) {
        if (check(lease, now) != Check::Ask) return false;
        pending_ = lease;
        openedAt_ = now;
        return true;
    }

    // The screen could not show the prompt after all. Not a refusal: the
    // next request may ask again at once.
    void withdraw(uint32_t lease) {
        if (pending_ == lease) pending_ = 0;
    }

    bool armed(uint32_t now) const {
        return pending_ != 0 && now - openedAt_ >= kArmMs &&
               now - openedAt_ < kPromptMs;
    }

    // Allow was pressed. True when it approved the lease on screen.
    bool approve(uint32_t now) {
        if (!armed(now)) return false;
        approved_ = pending_;
        pending_ = 0;
        return true;
    }

    // Deny was pressed, or the prompt timed out. Nothing changes when no
    // prompt is open.
    void close(uint32_t now) {
        if (pending_ == 0) return;
        pending_ = 0;
        closed_ = true;
        closedAt_ = now;
    }

    // The lease was released, expired, or its client disconnected: its
    // approval ends, and an open prompt counts as refused.
    void leaseEnded(uint32_t now) {
        approved_ = 0;
        close(now);
    }

    bool approved() const { return approved_ != 0; }
    bool prompting() const { return pending_ != 0; }

   private:
    uint32_t approved_ = 0;
    uint32_t pending_ = 0;
    uint32_t openedAt_ = 0;
    uint32_t closedAt_ = 0;
    bool closed_ = false;
};

}  // namespace ble_consent
