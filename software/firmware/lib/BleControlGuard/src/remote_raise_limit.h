#pragma once

#include <cstdint>

// How fast a Bluetooth app may raise a control. An approved app still cannot
// take speed, stroke or depth from low to high in one request: each request
// raises a control by at most kMaxRaise points, and only one raise per
// control goes through every kRaiseIntervalMs. Lowering is never held back.
// Pure logic, tested natively (test/test_ble_control_guard).
namespace raise_limit {

constexpr int kMaxRaise = 10;
constexpr uint32_t kRaiseIntervalMs = 200;

struct Step {
    int value;     // what to apply
    bool limited;  // value differs from the request
};

// One per control. Not thread safe: the device glue holds a lock.
class Limiter {
   public:
    Step apply(int current, int requested, uint32_t now) {
        if (requested <= current) return {requested, false};
        if (raised_ && now - lastRaise_ < kRaiseIntervalMs)
            return {current, true};
        const int value =
            requested - current > kMaxRaise ? current + kMaxRaise : requested;
        raised_ = true;
        lastRaise_ = now;
        return {value, value != requested};
    }

   private:
    bool raised_ = false;
    uint32_t lastRaise_ = 0;
};

}  // namespace raise_limit
